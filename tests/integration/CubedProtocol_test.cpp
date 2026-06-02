// Wave C2 — alignment of libcube's control-plane client against the *real*
// cubed binary (not a hand-written fake). cubed's param/preset/telemetry
// surface landed in cube commit e40ad30; this test spawns the daemon headless
// (`--no-drm --no-input --lifecycle mock`) and drives the param story end to
// end so any drift between libcube's Codec and cubed's wire format fails here
// rather than silently on the Pi.
//
// Wire shapes asserted below are the source of truth in
//   cube/crates/cube-proto/src/{event.rs,value.rs}
//   cube/cubed/src/param_store/mod.rs   (describe_schema_json / get-all)
//
// The test is skipped (not failed) when the cubed binary is unavailable, so a
// checkout without the sibling `cube` repo built still runs `ctest` green.

#include "ParamStore.h"
#include "control/Codec.h"
#include "control/ControlPlaneClient.h"
#include "control/SeqpacketConn.h"

#include <cube/Errors.h>
#include <cube/Params.h>

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>

// POSIX kill()/SIGTERM live in <signal.h>, not <csignal>.
#include <signal.h>  // NOLINT(hicpp-deprecated-headers,modernize-deprecated-headers)

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#ifndef CUBED_DEFAULT_BIN
#define CUBED_DEFAULT_BIN ""
#endif

namespace {

namespace fs = std::filesystem;
using nlohmann::json;
using namespace cube::detail;

// Resolve the cubed binary: $CUBE_CUBED_BIN wins, else the sibling-repo path
// baked in by CMake. Returns empty if neither exists.
[[nodiscard]] std::string findCubed() {
    if (const char* env = ::getenv("CUBE_CUBED_BIN"); env != nullptr && env[0] != '\0') {
        return fs::exists(env) ? std::string{env} : std::string{};
    }
    const std::string baked = CUBED_DEFAULT_BIN;
    return (!baked.empty() && fs::exists(baked)) ? baked : std::string{};
}

// Spawns a headless cubed against a throwaway apps/var tree and a fresh control
// socket; SIGTERMs and reaps it on teardown.
class CubedProcess {
public:
    explicit CubedProcess(const std::string& bin, std::string_view app) {
        std::array<char, 40> tmpl{};
        const std::string pattern = "/tmp/cube-c2-XXXXXX";
        std::memcpy(tmpl.data(), pattern.c_str(), pattern.size() + 1);
        const char* d = ::mkdtemp(tmpl.data());
        if (d == nullptr) {
            throw std::runtime_error("mkdtemp failed");
        }
        dir_ = d;
        const fs::path appDir = fs::path{dir_} / "apps" / app;
        fs::create_directories(appDir);
        fs::create_directories(fs::path{dir_} / "var");
        writeFile(fs::path{dir_} / "system.toml", kSystemToml);
        writeFile(appDir / "manifest.toml",
                  std::string{"[app]\nname = \""} + std::string{app} +
                      "\"\ndisplay_name = \"Test\"\nversion = \"1.0.0\"\ncategory = "
                      "\"visualizer\"\n");
        writeFile(appDir / "schema.toml", kSchemaToml);

        const std::string sys = (fs::path{dir_} / "system.toml").string();
        const std::string apps = (fs::path{dir_} / "apps").string();
        const std::string var = (fs::path{dir_} / "var").string();
        ctl_ = (fs::path{dir_} / "ctl").string();

        pid_ = ::fork();
        if (pid_ == 0) {
            const int devnull = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
            if (devnull >= 0) {
                ::dup2(devnull, STDOUT_FILENO);
                ::dup2(devnull, STDERR_FILENO);
            }
            std::vector<std::string> a = {bin,        "--system-toml", sys,
                                          "--apps-dir", apps,           "--apps-var-dir",
                                          var,        "--control-socket", ctl_,
                                          "--lifecycle", "mock",        "--no-drm",
                                          "--no-input"};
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

    // Block until the control socket appears (cubed is ready). Returns false on
    // timeout.
    [[nodiscard]] bool waitReady() const {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < deadline) {
            struct ::stat st{};
            if (::stat(ctl_.c_str(), &st) == 0 && S_ISSOCK(st.st_mode)) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return false;
    }

    [[nodiscard]] const std::string& ctl() const { return ctl_; }

private:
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

    static constexpr const char* kSchemaToml =
        "schema_version = 1\n"
        "[params.speed]\nkey = \"speed\"\ntype = \"float\"\ndefault = 0.5\nmin = 0.0\nmax = "
        "1.0\n"
        "[params.audio]\nkey = \"audio\"\ntype = \"bool\"\ndefault = true\n";

    std::string dir_;
    std::string ctl_;
    ::pid_t pid_{-1};
};

void setRecvTimeout(int fd) {
    timeval tv{.tv_sec = 3, .tv_usec = 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

// Connect a setter peer (hello only — `set`/`set-many` need no register) and
// build a raw `set` / `set-many` JSON message the way cubectl does.
[[nodiscard]] SeqpacketConn connectSetter(const std::string& ctl) {
    SeqpacketConn c = SeqpacketConn::connect(ctl);
    setRecvTimeout(c.fd());
    c.send(json{{"cmd", "hello"}, {"id", 1}, {"protocol_version", "1.0"}}.dump());
    std::array<char, 4096> buf{};
    (void)c.recv(buf);
    return c;
}

// Pull events off the client until an EvParamChanged / EvParamsChanged arrives,
// skipping lifecycle noise (app.started etc.). Returns nullptr-equivalent via
// the optional on timeout.
template <typename Ev>
[[nodiscard]] std::optional<Ev> awaitEvent(ControlPlaneClient& client) {
    for (int i = 0; i < 32; ++i) {
        auto inbound = client.receive();
        if (!inbound.has_value()) {
            return std::nullopt;  // EOF / recv timeout
        }
        if (auto* ev = std::get_if<WireEvent>(&*inbound)) {
            if (auto* hit = std::get_if<Ev>(ev)) {
                return *hit;
            }
        }
    }
    return std::nullopt;
}

TEST(CubedProtocol, SeedDescribeGetAllThenParamAndParamsChanged) {
    const std::string bin = findCubed();
    if (bin.empty()) {
        GTEST_SKIP() << "cubed binary not found (set CUBE_CUBED_BIN); skipping live test";
    }
    const CubedProcess cubed{bin, "rainbow"};
    ASSERT_TRUE(cubed.waitReady()) << "cubed control socket never appeared";

    // ── App connection: hello + register{mode:"dev"} (implicit subscribe) ────
    SeqpacketConn appConn = SeqpacketConn::connect(cubed.ctl());
    setRecvTimeout(appConn.fd());
    ControlPlaneClient client{std::make_unique<SeqpacketConn>(std::move(appConn))};
    // "dev" registers without an app-supervisor focus (which a standalone cubed
    // has none of) and implicitly subscribes us to our own app's param events.
    client.handshake("rainbow", "dev");

    // ── describe + get-all seed the store from cubed's schema ────────────────
    ParamStore store;
    ASSERT_TRUE(client.fetchInitialParams("rainbow", store))
        << "describe/get-all must succeed against a cubed that implements them";
    {
        const cube::Params p{std::make_shared<const ParamSnapshot>(store.snapshot())};
        EXPECT_FLOAT_EQ(p.getFloat("speed"), 0.5F);  // schema default
        EXPECT_TRUE(p.getBool("audio"));             // schema default
        // Wave C2 item 4 ("getInt of a string key returns a schema-typed
        // default") was dropped as incoherent/obsolete: get-all already seeds
        // every key with its current value, and a wrong-type read is an app
        // bug. The throw contract stands.
        EXPECT_THROW((void)p.getInt("speed"), cube::UnknownParamError);
    }

    // ── A peer drives `set speed 0.7` → we observe param.changed seq 1 ───────
    SeqpacketConn setter = connectSetter(cubed.ctl());
    setter.send(json{{"cmd", "set"},
                     {"id", 2},
                     {"app", "rainbow"},
                     {"key", "speed"},
                     {"value", {{"type", "float"}, {"value", 0.7}}}}
                    .dump());

    const auto pc = awaitEvent<EvParamChanged>(client);
    ASSERT_TRUE(pc.has_value()) << "param.changed never arrived";
    EXPECT_EQ(pc->app, "rainbow");
    EXPECT_EQ(pc->seq, 1U);
    EXPECT_EQ(pc->key, "speed");
    ASSERT_TRUE(std::holds_alternative<float>(pc->value));
    EXPECT_FLOAT_EQ(std::get<float>(pc->value), 0.7F);

    // Feeding it into the store bumps the app-visible seq, exactly as the
    // LocalBackend I/O thread does.
    store.set(pc->key, pc->value);
    {
        const cube::Params p{std::make_shared<const ParamSnapshot>(store.snapshot())};
        EXPECT_FLOAT_EQ(p.getFloat("speed"), 0.7F);
        EXPECT_EQ(p.seq(), 1U);
    }

    // ── `set-many` arrives as a single params.changed batch (seq 2) ──────────
    // This is the same code path cubed uses for preset.load (source=preset),
    // so it stands in for the "preset is a batch params delta" assertion.
    setter.send(json{{"cmd", "set-many"},
                     {"id", 3},
                     {"app", "rainbow"},
                     {"values",
                      {{"speed", {{"type", "float"}, {"value", 0.3}}},
                       {"audio", {{"type", "bool"}, {"value", false}}}}}}
                    .dump());

    const auto psc = awaitEvent<EvParamsChanged>(client);
    ASSERT_TRUE(psc.has_value()) << "params.changed never arrived";
    EXPECT_EQ(psc->app, "rainbow");
    EXPECT_EQ(psc->seq, 2U);
    EXPECT_EQ(psc->values.size(), 2U);
    ASSERT_TRUE(psc->values.contains("speed") &&
                std::holds_alternative<float>(psc->values.at("speed")));
    EXPECT_FLOAT_EQ(std::get<float>(psc->values.at("speed")), 0.3F);
    ASSERT_TRUE(psc->values.contains("audio") &&
                std::holds_alternative<bool>(psc->values.at("audio")));
    EXPECT_FALSE(std::get<bool>(psc->values.at("audio")));

    store.setMany(psc->values);
    {
        const cube::Params p{std::make_shared<const ParamSnapshot>(store.snapshot())};
        EXPECT_FLOAT_EQ(p.getFloat("speed"), 0.3F);
        EXPECT_FALSE(p.getBool("audio"));
        EXPECT_EQ(p.seq(), 2U);  // single bump for the whole batch
    }
}

TEST(CubedProtocol, DescribeInvariantsMatchSchema) {
    const std::string bin = findCubed();
    if (bin.empty()) {
        GTEST_SKIP() << "cubed binary not found (set CUBE_CUBED_BIN); skipping live test";
    }
    const CubedProcess cubed{bin, "rainbow"};
    ASSERT_TRUE(cubed.waitReady()) << "cubed control socket never appeared";

    SeqpacketConn conn = SeqpacketConn::connect(cubed.ctl());
    setRecvTimeout(conn.fd());
    conn.send(json{{"cmd", "hello"}, {"id", 1}, {"protocol_version", "1.0"}}.dump());
    std::array<char, 65536> buf{};
    (void)conn.recv(buf);

    conn.send(json{{"cmd", "describe"}, {"id", 2}, {"app", "rainbow"}}.dump());
    const auto n = conn.recv(buf);
    ASSERT_TRUE(n.has_value() && *n > 0);
    const json resp = json::parse(std::string_view{buf.data(), *n}, nullptr, false);
    ASSERT_FALSE(resp.is_discarded());
    ASSERT_TRUE(resp.value("ok", false));
    const json& result = resp.at("result");
    EXPECT_EQ(result.at("schema_version").get<int>(), 1);

    // Index the params array by key and assert type/min/max/default per schema.
    std::map<std::string, json> byKey;
    for (const json& p : result.at("params")) {
        byKey[p.at("key").get<std::string>()] = p;
    }
    ASSERT_TRUE(byKey.count("speed"));
    const json& speed = byKey.at("speed");
    EXPECT_EQ(speed.at("type").get<std::string>(), "float");
    EXPECT_FLOAT_EQ(speed.at("default").at("value").get<float>(), 0.5F);
    EXPECT_FLOAT_EQ(speed.at("min").at("value").get<float>(), 0.0F);
    EXPECT_FLOAT_EQ(speed.at("max").at("value").get<float>(), 1.0F);

    ASSERT_TRUE(byKey.count("audio"));
    const json& audio = byKey.at("audio");
    EXPECT_EQ(audio.at("type").get<std::string>(), "bool");
    EXPECT_TRUE(audio.at("default").at("value").get<bool>());
}

}  // namespace
