// W3.5 ALIGNMENT — libcube's overlay + transition client driven against the
// *real* cubed binary over a real Unix SEQPACKET socket (SDS v7 §5.13, §5.7.1,
// §6.1). Until now the libcube overlay client (ClientOverlay_test.cpp) was only
// exercised against a hand-written fake cubed, and cubed's own overlay path was
// only exercised in-process (cubed/tests/*_wired.rs). This test closes that gap:
// it spawns the production `cubed` binary headless (mock lifecycle + mock DRM so
// `buffer.release` flows, mock input so the modal grab wires) and drives the
// real ControlPlaneClient / cube::Overlay API against it, asserting the full
// overlay LIFECYCLE round-trips with no wire divergence:
//
//   1. handshake + register                          (hello / register{dev})
//   2. a focus/launch TRANSITION hint is accepted    (focus { transition })
//   3. overlay.acquire over self                      → a real {layer}
//   4. present an ARGB8888 buffer into {layer}         → exactly one buffer.release
//   5. an overlay.dismissed is surfaced               (reason "blanked")
//   6. overlay.release round-trips                     (verb accepted)
//
// cubed is the wire authority. If real cubed rejects any SDK message, that is an
// ALIGNMENT defect to be fixed in libcube (never in cubed). The binary path is
// baked by CMake (sibling `../core/target/debug/cubed`) and overridable via
// $CUBE_CUBED_BIN. When cubed is absent (e.g. a standalone CI runner that does
// not build the sibling core repo) the test skips, matching the CubedProtocol
// live-integration tests; the round-trip is proven on hardware or on a
// cubed-provisioned runner.
//
// On overlay.dismissed: cubed emits `overlay.dismissed` to an owner when the
// overlay is taken away out from under it — focus-loss (§6.1) or display BLANK
// (§5.12) — NOT on the owner's own `overlay.release` (the releaser already
// knows; cubed/src/input_wiring/focus.rs is the only emitter). A launcher-owned
// over-self overlay is not dropped by a focus *switch* (that dismisses the
// outgoing App's overlays, and the launcher is not an App), so the deterministic
// way to surface a dismissal here is an admin `power.blank` while the overlay is
// up — exactly as cubed/tests/overlay_dismissed_on_blank_wired.rs drives it.

#include "control/Codec.h"
#include "control/ControlPlaneClient.h"
#include "control/Messages.h"
#include "control/SeqpacketConn.h"

#include <cube/Overlay.h>

#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>

// POSIX kill()/SIGTERM live in <signal.h>, not <csignal>.
#include <signal.h>  // NOLINT(hicpp-deprecated-headers,modernize-deprecated-headers)

#include <gtest/gtest.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#ifndef CUBED_DEFAULT_BIN
#define CUBED_DEFAULT_BIN ""
#endif

namespace {

namespace fs = std::filesystem;
using namespace cube::detail;

// ── Overlay buffer geometry (full display; matches the wired tests) ───────────
constexpr std::uint32_t kDimW = 384;
constexpr std::uint32_t kDimH = 64;
constexpr std::uint32_t kBaseBufferId = 1;     // RGB565 base layer
constexpr std::uint32_t kOverlayBufferId = 2;  // ARGB8888 overlay layer

// Resolve the cubed binary: $CUBE_CUBED_BIN wins, else the sibling-repo path
// baked in by CMake. Returns empty if neither exists.
[[nodiscard]] std::string findCubed() {
    if (const char* env = ::getenv("CUBE_CUBED_BIN"); env != nullptr && env[0] != '\0') {
        return fs::exists(env) ? std::string{env} : std::string{};
    }
    const std::string baked = CUBED_DEFAULT_BIN;
    return (!baked.empty() && fs::exists(baked)) ? baked : std::string{};
}

// A fully-sealed memfd (SHRINK | GROW | SEAL) of exactly `size` bytes — the seal
// set cubed's BufferManager requires (SDS §5.1/§5.3). Returns -1 on failure.
[[nodiscard]] int makeSealedMemfd(std::size_t size) {
    const int fd = ::memfd_create("cube-overlay-test", MFD_ALLOW_SEALING | MFD_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    if (::ftruncate(fd, static_cast<off_t>(size)) != 0 ||
        ::fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

// Spawns a headless real cubed against a throwaway apps/var tree with fresh
// control + admin sockets. Unlike the param-only CubedProtocol harness this runs
// WITH the mock DRM thread (so overlay `present` produces `buffer.release`, I2)
// and WITH the mock input backend (so a modal overlay's grab is wired, §5.7.1).
// CUBED_TEST_PEER_CRED_APP classifies the ctl peer as an App (the test runner's
// uid is not `cube-app`), matching the *_wired.rs peer_cred_override; the admin
// socket stays admin-capable regardless, so `power.blank` works.
class CubedProcess {
public:
    explicit CubedProcess(const std::string& bin) {
        std::array<char, 64> tmpl{};
        const std::string pattern = "/tmp/cube-w35-XXXXXX";
        std::memcpy(tmpl.data(), pattern.c_str(), pattern.size() + 1);
        const char* d = ::mkdtemp(tmpl.data());
        if (d == nullptr) {
            throw std::runtime_error("mkdtemp failed");
        }
        dir_ = d;
        // The overlay owner registers as "launcher" (always allowed to acquire,
        // cubed compositor::overlay_acquire_allowed). Its manifest must exist.
        const fs::path appDir = fs::path{dir_} / "apps" / "launcher";
        fs::create_directories(appDir);
        fs::create_directories(fs::path{dir_} / "var");
        writeFile(fs::path{dir_} / "system.toml", kSystemToml);
        writeFile(appDir / "manifest.toml",
                  "[app]\nname = \"launcher\"\ndisplay_name = \"Launcher\"\nversion = "
                  "\"1.0.0\"\ncategory = \"system\"\n");

        const std::string sys = (fs::path{dir_} / "system.toml").string();
        const std::string apps = (fs::path{dir_} / "apps").string();
        const std::string var = (fs::path{dir_} / "var").string();
        ctl_ = (fs::path{dir_} / "ctl").string();
        admin_ = (fs::path{dir_} / "admin").string();

        pid_ = ::fork();
        if (pid_ == 0) {
            const int devnull = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
            if (devnull >= 0) {
                ::dup2(devnull, STDOUT_FILENO);
                ::dup2(devnull, STDERR_FILENO);
            }
            ::setenv("CUBED_TEST_PEER_CRED_APP", "1", 1);
            std::vector<std::string> a = {bin,
                                          "--system-toml", sys,
                                          "--apps-dir", apps,
                                          "--apps-var-dir", var,
                                          "--control-socket", ctl_,
                                          "--admin-socket", admin_,
                                          "--lifecycle", "mock",
                                          "--drm-backend", "mock"};
            std::vector<char*> argv;
            argv.reserve(a.size() + 1);
            for (auto& s : a) {
                argv.push_back(s.data());
            }
            argv.push_back(nullptr);
            ::execv(bin.c_str(), argv.data());
            ::_exit(127);
        }
    }

    CubedProcess(const CubedProcess&) = delete;
    CubedProcess& operator=(const CubedProcess&) = delete;
    CubedProcess(CubedProcess&&) = delete;
    CubedProcess& operator=(CubedProcess&&) = delete;

    ~CubedProcess() {
        if (pid_ > 0) {
            ::kill(pid_, SIGTERM);
            int status = 0;
            ::waitpid(pid_, &status, 0);
        }
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }

    // Block until both sockets appear (cubed is ready). Returns false on timeout.
    [[nodiscard]] bool waitReady() const {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        while (std::chrono::steady_clock::now() < deadline) {
            if (isSock(ctl_) && isSock(admin_)) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return false;
    }

    [[nodiscard]] const std::string& ctl() const { return ctl_; }
    [[nodiscard]] const std::string& admin() const { return admin_; }

private:
    static bool isSock(const std::string& path) {
        struct ::stat st{};
        return ::stat(path.c_str(), &st) == 0 && S_ISSOCK(st.st_mode);
    }

    static void writeFile(const fs::path& p, const std::string& contents) {
        std::ofstream f{p};
        if (!f) {
            throw std::runtime_error("failed to open " + p.string());
        }
        f << contents;
    }

    static constexpr const char* kSystemToml =
        "[display]\ndrm_driver = \"vkms\"\nconnector = \"Writeback-1\"\nmode = "
        "\"384x64@60\"\nrefresh_hz = 60\nspi_clock_hz = 35_000_000\n"
        "[remote_render]\nenabled = false\nbind = \"127.0.0.1\"\nport = 2017\nmtu_hint = "
        "\"jumbo_recommended\"\n"
        "[input]\nsystem_controller_name_pattern = \"8BitDo*\"\nkey_back = "
        "\"BTN_SELECT\"\nkey_home = \"BTN_START\"\nkey_power = \"BTN_MODE\"\n"
        "[imu]\nxy_rotation_deg = 0.0\nxz_rotation_deg = 0.0\nyz_rotation_deg = 0.0\n"
        "[transitions]\nmode = \"hard_cut\"\n"
        "[power]\nidle_blank_after_sec = 0\n";

    std::string dir_;
    std::string ctl_;
    std::string admin_;
    ::pid_t pid_{-1};
};

// Drive the SOCK_STREAM admin socket: connect, line-framed hello, then one
// fire-and-forget command (e.g. power.blank). Mirrors the admin driver in
// overlay_dismissed_on_blank_wired.rs. Returns false on any transport failure.
bool adminCommand(const std::string& path, const std::string& cmdJsonLine) {
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return false;
    }
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return false;
    }
    timeval tv{.tv_sec = 3, .tv_usec = 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    const std::string hello = R"({"id":1,"cmd":"hello","protocol_version":"1.0"})"
                              "\n";
    if (::send(fd, hello.data(), hello.size(), MSG_NOSIGNAL) < 0) {
        ::close(fd);
        return false;
    }
    std::array<char, 4096> buf{};
    (void)::recv(fd, buf.data(), buf.size(), 0);  // drain the hello ack line

    const std::string line = cmdJsonLine + "\n";
    const bool ok = ::send(fd, line.data(), line.size(), MSG_NOSIGNAL) >= 0;
    // Keep the admin connection open briefly so cubed processes the command
    // before teardown could race it; the dismissal is observed on the ctl conn.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ::close(fd);
    return ok;
}

// Register one fully-sealed framebuffer of the right size for `format`.
void registerOverlayBuffer(ControlPlaneClient& client, std::uint32_t bufferId,
                           BufferFormat format) {
    const std::uint32_t bpp = (format == BufferFormat::Argb8888) ? 4U : 2U;
    const std::uint32_t stride = kDimW * bpp;
    const std::uint32_t size = stride * kDimH;
    const int fd = makeSealedMemfd(size);
    ASSERT_GE(fd, 0) << "makeSealedMemfd failed: " << std::strerror(errno);
    client.registerBuffer(bufferId, fd, kDimW, kDimH, stride, size, format);
    ::close(fd);
}

// Pull inbound messages (from the setup-phase pending queue first, then live off
// the socket) until `pred` matches a WireEvent or the wall-clock deadline lapses.
// The connection's recv timeout bounds each blocking read so a missing event
// fails as a timeout rather than hanging.
template <typename Pred>
[[nodiscard]] std::optional<WireEvent> awaitEvent(ControlPlaneClient& client,
                                                  std::vector<WireEvent>& pending, Pred pred,
                                                  std::chrono::milliseconds budget) {
    for (auto& ev : pending) {
        if (pred(ev)) {
            return ev;
        }
    }
    pending.clear();
    const auto deadline = std::chrono::steady_clock::now() + budget;
    while (std::chrono::steady_clock::now() < deadline) {
        auto inbound = client.receive();
        if (!inbound.has_value()) {
            continue;  // recv timeout (or EOF) — re-check the deadline
        }
        if (auto* ev = std::get_if<WireEvent>(&*inbound); ev != nullptr) {
            if (pred(*ev)) {
                return *ev;
            }
        }
    }
    return std::nullopt;
}

TEST(RealCubedOverlay, AcquirePresentTransitionDismissReleaseRoundTrip) {
    const std::string bin = findCubed();
    if (bin.empty()) {
        GTEST_SKIP() << "cubed binary not found (set CUBE_CUBED_BIN, or build it with "
                        "`cargo build -p cubed` in components/core); skipping live "
                        "round-trip. Proven on hardware / a cubed-provisioned runner.";
    }

    const CubedProcess cubed{bin};
    ASSERT_TRUE(cubed.waitReady()) << "cubed control/admin sockets never appeared";

    // ── Connect the real libcube client over the real ctl socket ──────────────
    SeqpacketConn conn = SeqpacketConn::connect(cubed.ctl());
    ASSERT_TRUE(conn.setRecvTimeout(std::chrono::milliseconds{1000}));
    ControlPlaneClient client{std::make_unique<SeqpacketConn>(std::move(conn))};

    // 1. handshake + register (dev mode: no app-supervisor focus). The owner is
    //    "launcher", which cubed always permits to acquire overlays.
    client.handshake("launcher", "dev");

    // 2. A focus/launch TRANSITION hint must be accepted by real cubed. This
    //    exercises the SDK's TransitionSpec encoding against cubed's serde: a
    //    crossfade with an explicit duration. focus→launcher is the Home verb
    //    (always OK) and round-trips the `transition` wire shape; a divergent
    //    encoding would make cubed reject the request.
    EXPECT_TRUE(client.focusApp(
        "launcher", TransitionSpec{TransitionKind::Crossfade, /*duration_ms=*/200U}))
        << "real cubed must accept a focus request carrying a transition hint";

    // 3. Register a base (RGB565) and an overlay (ARGB8888) buffer, then acquire
    //    a modal overlay over self → a real layer id assigned by cubed.
    registerOverlayBuffer(client, kBaseBufferId, BufferFormat::Rgb565);
    if (::testing::Test::HasFatalFailure()) {
        return;
    }
    registerOverlayBuffer(client, kOverlayBufferId, BufferFormat::Argb8888);
    if (::testing::Test::HasFatalFailure()) {
        return;
    }

    const std::optional<std::uint32_t> layer =
        client.acquireOverlay(OverlayInputMode::Modal);
    ASSERT_TRUE(layer.has_value()) << "real cubed must return a layer id from overlay.acquire";

    // Events parked by the setup-phase request() calls (e.g. the I5 input
    // snapshot the modal grab pushes to the owner) are replayed first by
    // awaitEvent below.
    std::vector<WireEvent> pending = client.takePendingEvents();

    // 4. Present a base frame, then the ARGB8888 overlay frame into {layer}.
    //    cubed composes the overlay above the base and emits exactly one
    //    buffer.release for the overlay buffer (I2) — proving the present was
    //    accepted at the production socket→dispatch→DRM path.
    EXPECT_TRUE(client.sendPresent(/*seq=*/1, kBaseBufferId));
    EXPECT_TRUE(client.sendPresent(/*seq=*/2, kOverlayBufferId, *layer));

    int overlayReleases = 0;
    const auto relDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < relDeadline && overlayReleases < 2) {
        auto hit = awaitEvent(
            client, pending,
            [](const WireEvent& ev) {
                const auto* rel = std::get_if<EvBufferRelease>(&ev);
                return rel != nullptr && rel->buffer_id == kOverlayBufferId;
            },
            std::chrono::milliseconds{1000});
        if (!hit.has_value()) {
            break;
        }
        ++overlayReleases;
    }
    EXPECT_EQ(overlayReleases, 1)
        << "exactly one buffer.release per accepted overlay present (I2)";

    // 5. Surface an overlay.dismissed. cubed emits it when the overlay is taken
    //    away — here via an admin power.blank while the overlay is up (§5.12,
    //    §6.1). reason must be "blanked" and the event must name our layer.
    ASSERT_TRUE(adminCommand(cubed.admin(), R"({"id":2,"cmd":"power.blank"})"))
        << "admin power.blank must reach cubed";

    const auto dismissed = awaitEvent(
        client, pending,
        [](const WireEvent& ev) { return std::holds_alternative<EvOverlayDismissed>(ev); },
        std::chrono::milliseconds{5000});
    ASSERT_TRUE(dismissed.has_value())
        << "the owner must receive overlay.dismissed when the display blanks while its "
           "overlay is up";
    const auto& dm = std::get<EvOverlayDismissed>(*dismissed);
    EXPECT_EQ(dm.layer, *layer) << "overlay.dismissed must name the acquired layer";
    EXPECT_EQ(dm.reason, "blanked") << "blank dismissal reason must be \"blanked\"";
    // The public enum mapping must agree with the wire token.
    EXPECT_EQ(cube::overlayDismissReasonFromWire(dm.reason),
              cube::OverlayDismissReason::Blanked);

    // 6. overlay.release round-trips: the verb is accepted by real cubed (the
    //    layer is already gone after the blank, so this is the idempotent
    //    cleanup path — cubed still answers OK).
    EXPECT_TRUE(client.releaseOverlay(*layer))
        << "real cubed must accept overlay.release { layer }";

    client.shutdownConnection();
}

}  // namespace
