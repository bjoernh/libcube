// End-to-end loopback test for LocalBackend: a fake cubed listens on a real
// AF_UNIX SEQPACKET socket, performs the handshake, receives the three
// framebuffers over SCM_RIGHTS, mmaps one read-only, and verifies that the
// frame the app drew arrives byte-correct through the shared-memory pipeline.

#include "control/Codec.h"
#include "frontend/Pack.h"

#include <cube/cube.h>

#include <nlohmann/json.hpp>

#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

using nlohmann::json;

constexpr int kFrames = 8;

// Packed strip face order is left | front | right | back | top | bottom, each
// face 64 px wide. The front face therefore starts at strip column 64.
constexpr std::size_t kFrontFaceStripOffset = 64;

// ── A test app that paints a known colour and stops after kFrames ────────────
class PaintApp final : public cube::CubeApp {
public:
    PaintApp() : cube::CubeApp("itest", 120) {}
    bool loop() override {
        screen(cube::ScreenNumber::front).setPixel(0, 0, cube::Color::red());
        return ++frame_ < kFrames;
    }

private:
    int frame_{0};
};

// ── Minimal fake cubed over a real SEQPACKET socket ─────────────────────────
class FakeCubed {
public:
    FakeCubed() {
        std::array<char, 32> tmpl{};
        const std::string pattern = "/tmp/cube-itest-XXXXXX";
        std::memcpy(tmpl.data(), pattern.c_str(), pattern.size() + 1);
        const char* dir = ::mkdtemp(tmpl.data());
        if (dir == nullptr) {
            throw std::runtime_error("mkdtemp failed");
        }
        dir_ = dir;
        path_ = dir_ + "/ctl";

        listenFd_ = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::memcpy(addr.sun_path, path_.c_str(), path_.size());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — POSIX sockaddr punning
        if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            throw std::runtime_error("bind failed");
        }
        if (::listen(listenFd_, 1) != 0) {
            throw std::runtime_error("listen failed");
        }
    }

    FakeCubed(const FakeCubed&) = delete;
    FakeCubed& operator=(const FakeCubed&) = delete;
    FakeCubed(FakeCubed&&) = delete;
    FakeCubed& operator=(FakeCubed&&) = delete;

    ~FakeCubed() {
        if (connFd_ >= 0) {
            ::close(connFd_);
        }
        if (listenFd_ >= 0) {
            ::close(listenFd_);
        }
        for (auto& [id, fd] : bufferFds_) {
            ::close(fd);
        }
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

    // Emit one param.changed (speed=0.7, seq=1) on the first present, before
    // that present's buffer.release, so the I/O thread applies it ahead of the
    // release that unblocks later render frames.
    void enableParamInjection() { injectParam_ = true; }

    // Emit one input.event (btn_a press) on the first present, before that
    // present's buffer.release, so the I/O thread feeds the global InputState
    // ahead of the release that unblocks later render frames.
    void enableInputInjection() { injectInput_ = true; }

    // Emit one input.device_state {connected:true} on the first present, so the
    // I/O thread marks the global InputState connected before later frames run.
    void enableDeviceStateInjection() { injectDeviceState_ = true; }

    // Emit one input.player_connected {player:1} on the first present. This is
    // what the multiplayer input pump sends (NOT device_state), so it must flip
    // the player-1 slot's connection flag — the regression behind "all snakes
    // AI" on the cube.
    void enablePlayerConnectedInjection() { injectPlayerConnected_ = true; }

    // Emit input.player_connected {player:1} DURING SETUP — the instant the
    // register reply is sent, before the client has done its buffer.register /
    // get-all round-trips or spawned its I/O thread. This is the cube#9
    // cold-path: cubed re-delivers the focus-gain payload the moment an app's
    // name binds (a supervised launch focuses the app *before* it connects), so
    // the event lands while LocalBackend is still in its synchronous setup loop.
    // That loop used to DROP every event, so Joystick(slot).isConnected() stayed
    // false and multiplayer games ran all-AI even with a pad seated pre-launch.
    void enablePlayerConnectedDuringSetup() { injectPlayerConnectedSetup_ = true; }

    // Emit one app.stopped naming a *different* app on the first present. A
    // persistent app (e.g. the launcher) must ignore this broadcast and keep
    // running — only a stop naming itself means "tear down".
    void enableForeignStopInjection() { injectForeignStop_ = true; }

    [[nodiscard]] const std::string& path() const { return path_; }
    [[nodiscard]] int presentCount() const { return presents_.load(); }
    [[nodiscard]] int bufferRegisterCount() const { return static_cast<int>(bufferFds_.size()); }
    [[nodiscard]] std::uint16_t frontFacePixel() const { return frontFacePixel_.load(); }
    [[nodiscard]] bool sawValidFds() const { return allFdsValid_.load(); }

    void serve() {
        connFd_ = ::accept4(listenFd_, nullptr, nullptr, SOCK_CLOEXEC);
        if (connFd_ < 0) {
            return;
        }
        bool sawFrame = false;
        while (true) {
            std::array<char, 65536> buf{};
            int fd = -1;
            const ssize_t n = recvWithFd(buf.data(), buf.size(), &fd);
            if (n <= 0) {
                break;  // EOF / shutdown
            }
            const json j = json::parse(std::string_view{buf.data(), static_cast<std::size_t>(n)},
                                       nullptr, false);
            if (j.is_discarded() || !j.contains("cmd")) {
                continue;
            }
            const std::string cmd = j.at("cmd").get<std::string>();
            const std::uint64_t id = j.at("id").get<std::uint64_t>();

            if (cmd == "hello" || cmd == "register") {
                replyOk(id);
                if (cmd == "register" && injectPlayerConnectedSetup_) {
                    // Land the focus-gain connect event in the setup window,
                    // before the client reads its next response (buffer.register).
                    sendPlayerConnected(1);
                }
            } else if (cmd == "buffer.register") {
                const std::uint32_t bid = j.at("buffer_id").get<std::uint32_t>();
                if (fd >= 0) {
                    bufferFds_[bid] = fd;
                } else {
                    allFdsValid_ = false;
                }
                replyOk(id);
            } else if (cmd == "describe" || cmd == "get-all") {
                // Deliberately reject so this test exercises LocalBackend's
                // graceful-degradation path (run on an empty store). The live
                // describe/get-all contract is covered against real cubed in
                // CubedProtocol_test.cpp.
                replyError(id, "EUNKNOWN");
            } else if (cmd == "present") {
                const std::uint32_t bid = j.at("buffer_id").get<std::uint32_t>();
                const std::uint64_t seq = j.at("seq").get<std::uint64_t>();
                if (!sawFrame) {
                    sampleFrame(bid);
                    sawFrame = true;
                    if (injectParam_) {
                        sendParamChanged();
                    }
                    if (injectInput_) {
                        sendInputEvent();
                    }
                    if (injectDeviceState_) {
                        sendDeviceState(true);
                    }
                    if (injectPlayerConnected_) {
                        sendPlayerConnected(1);
                    }
                    if (injectForeignStop_) {
                        sendForeignAppStopped();
                    }
                }
                ++presents_;
                sendBufferRelease(bid, seq);
            }
        }
    }

private:
    ssize_t recvWithFd(char* buf, std::size_t len, int* outFd) {
        iovec iov{.iov_base = buf, .iov_len = len};
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        std::array<char, CMSG_SPACE(sizeof(int))> control{};
        msg.msg_control = control.data();
        msg.msg_controllen = control.size();
        const ssize_t n = ::recvmsg(connFd_, &msg, 0);
        *outFd = -1;
        if (n > 0) {
            for (cmsghdr* c = CMSG_FIRSTHDR(&msg); c != nullptr; c = CMSG_NXTHDR(&msg, c)) {
                if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
                    std::memcpy(outFd, CMSG_DATA(c), sizeof(int));
                }
            }
        }
        return n;
    }

    void sendJson(const json& j) {
        const std::string s = j.dump();
        (void)::send(connFd_, s.data(), s.size(), MSG_NOSIGNAL);
    }
    void replyOk(std::uint64_t id) { sendJson(json{{"id", id}, {"ok", true}}); }
    void replyError(std::uint64_t id, const std::string& code) {
        sendJson(json{{"id", id}, {"ok", false}, {"error", {{"code", code}, {"message", ""}}}});
    }
    void sendBufferRelease(std::uint32_t bid, std::uint64_t seq) {
        sendJson(json{{"event", "buffer.release"},
                      {"buffer_id", bid},
                      {"seq", seq},
                      {"reason", "displayed"}});
    }
    void sendParamChanged() {
        sendJson(json{{"event", "param.changed"},
                      {"app", "itest"},
                      {"seq", 1},
                      {"key", "speed"},
                      {"value", {{"type", "float"}, {"value", 0.7}}},
                      {"source", "cubectl"}});
    }
    void sendInputEvent() {
        sendJson(json{{"event", "input.event"},
                      {"input_seq", 1},
                      {"t_us", 0},
                      {"type", "btn"},
                      {"code", "btn_a"},
                      {"value", 1}});
    }
    void sendForeignAppStopped() {
        sendJson(json{{"event", "app.stopped"}, {"app", "someotherapp"}});
    }
    void sendDeviceState(bool connected) {
        sendJson(json{{"event", "input.device_state"},
                      {"device", "8BitDo SN30 Pro"},
                      {"connected", connected}});
    }
    void sendPlayerConnected(int player) {
        sendJson(json{{"event", "input.player_connected"},
                      {"player", player},
                      {"name", "8BitDo SN30 Pro"},
                      {"vid_pid", "2dc8:6101"}});
    }

    void sampleFrame(std::uint32_t bid) {
        const auto it = bufferFds_.find(bid);
        if (it == bufferFds_.end()) {
            return;
        }
        void* map = ::mmap(nullptr, cube::detail::kStripBytes, PROT_READ, MAP_SHARED, it->second, 0);
        if (map == MAP_FAILED) {
            return;
        }
        frontFacePixel_ = static_cast<const std::uint16_t*>(map)[kFrontFaceStripOffset];
        ::munmap(map, cube::detail::kStripBytes);
    }

    std::string dir_;
    std::string path_;
    int listenFd_{-1};
    int connFd_{-1};
    std::map<std::uint32_t, int> bufferFds_;
    std::atomic<int> presents_{0};
    std::atomic<std::uint16_t> frontFacePixel_{0};
    std::atomic<bool> allFdsValid_{true};
    bool injectParam_{false};
    bool injectInput_{false};
    bool injectForeignStop_{false};
    bool injectDeviceState_{false};
    bool injectPlayerConnected_{false};
    bool injectPlayerConnectedSetup_{false};
};

// Records the highest param-snapshot seq and value it ever sees, so the test
// can assert that a cubed param.changed reaches a running app through the whole
// ioLoop → ParamStore → publishSnapshot → params() pipeline.
class ParamObserverApp final : public cube::CubeApp {
public:
    ParamObserverApp() : cube::CubeApp("itest", 120) {}
    bool loop() override {
        screen(cube::ScreenNumber::front).setPixel(0, 0, cube::Color::red());
        const std::uint64_t s = params().seq();
        maxSeq_ = std::max(maxSeq_, s);
        if (s >= 1) {  // a seq bump means the injected "speed" key is present
            observed_ = params().getFloat("speed");
            observedOk_ = true;
        }
        return ++frame_ < kFrames;
    }
    [[nodiscard]] std::uint64_t maxSeq() const { return maxSeq_; }
    [[nodiscard]] bool observedOk() const { return observedOk_; }
    [[nodiscard]] float observed() const { return observed_; }

private:
    int frame_{0};
    std::uint64_t maxSeq_{0};
    bool observedOk_{false};
    float observed_{0.0F};
};

TEST(LocalBackendIntegration, paramChangedReachesRunningApp) {
    FakeCubed fake;
    fake.enableParamInjection();
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    ParamObserverApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    // The injected param.changed (seq 1) is applied by the I/O thread before
    // the buffer.release that frees buffers for reuse, so by the time the
    // render loop recycles a buffer it observes the new snapshot.
    EXPECT_GE(app.maxSeq(), 1U);
    EXPECT_TRUE(app.observedOk());
    EXPECT_FLOAT_EQ(app.observed(), 0.7F);
}

// Reads a Joystick each frame so the test can assert that a cubed input.event
// reaches a running app through ioLoop → InputState → latch → Joystick.
class ButtonObserverApp final : public cube::CubeApp {
public:
    ButtonObserverApp() : cube::CubeApp("itest", 120) {}
    bool loop() override {
        screen(cube::ScreenNumber::front).setPixel(0, 0, cube::Color::red());
        if (joystick_.justPressed(cube::Btn::A)) {
            sawPress_ = true;
        }
        if (joystick_.isHeld(cube::Btn::A)) {
            sawHeld_ = true;
        }
        return ++frame_ < kFrames;
    }
    [[nodiscard]] bool sawPress() const { return sawPress_; }
    [[nodiscard]] bool sawHeld() const { return sawHeld_; }

private:
    cube::Joystick joystick_;
    int frame_{0};
    bool sawPress_{false};
    bool sawHeld_{false};
};

TEST(LocalBackendIntegration, inputEventReachesRunningApp) {
    FakeCubed fake;
    fake.enableInputInjection();
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    ButtonObserverApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(app.sawPress());  // justPressed latched for exactly one frame
    EXPECT_TRUE(app.sawHeld());   // and held thereafter
}

// Reads Joystick::isConnected() each frame so the test can assert that a cubed
// input.device_state {connected:true} flips the app-visible connection flag.
// Regression for the "0-player" bug: LocalBackend used to ignore device_state,
// so isConnected() was stuck false on hardware and games that gate input on it
// (Snake, Breakout3D, PortalCube) ran all-AI even with a pad attached.
class ConnectionObserverApp final : public cube::CubeApp {
public:
    ConnectionObserverApp() : cube::CubeApp("itest", 120) {}
    bool loop() override {
        screen(cube::ScreenNumber::front).setPixel(0, 0, cube::Color::red());
        if (joystick_.isConnected()) {
            sawConnected_ = true;
        }
        return ++frame_ < kFrames;
    }
    [[nodiscard]] bool sawConnected() const { return sawConnected_; }

private:
    cube::Joystick joystick_;
    int frame_{0};
    bool sawConnected_{false};
};

TEST(LocalBackendIntegration, deviceStateConnectedReachesRunningApp) {
    FakeCubed fake;
    fake.enableDeviceStateInjection();
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    ConnectionObserverApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(app.sawConnected());  // device_state{connected:true} reached Joystick
}

// Reads Joystick(player=1)::isConnected() each frame. The multiplayer input
// pump announces pads with input.player_connected {player}, NOT device_state;
// without handling that event, isConnected() stays false for every slot and
// multiplayer games (Snake's 2-player mode) run all-AI. Regression for "all
// snakes always AI controlled".
class PlayerSlotObserverApp final : public cube::CubeApp {
public:
    PlayerSlotObserverApp() : cube::CubeApp("itest", 120) {}
    bool loop() override {
        screen(cube::ScreenNumber::front).setPixel(0, 0, cube::Color::red());
        if (joystick1_.isConnected()) {
            sawConnected_ = true;
        }
        return ++frame_ < kFrames;
    }
    [[nodiscard]] bool sawConnected() const { return sawConnected_; }

private:
    cube::Joystick joystick1_{1};  // player slot 1 (Player 2)
    int frame_{0};
    bool sawConnected_{false};
};

TEST(LocalBackendIntegration, playerConnectedMarksThatSlotConnected) {
    FakeCubed fake;
    fake.enablePlayerConnectedInjection();
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    PlayerSlotObserverApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(app.sawConnected());  // player_connected{player:1} reached Joystick(1)
}

// Regression for cube#9 cold-path: a player_connected that arrives DURING SETUP
// (before the I/O thread is spawned) must still reach the app. cubed re-delivers
// the focus-gain payload the moment a supervised-launched app's name binds —
// which is while LocalBackend is mid-setup doing buffer.register / get-all. The
// setup read loop used to silently drop those events, so a pad seated before
// launch never connected and multiplayer Snake ran all-AI. The fix buffers
// non-param setup-phase events and replays them when the I/O thread starts.
TEST(LocalBackendIntegration, playerConnectedDuringSetupReachesApp) {
    FakeCubed fake;
    fake.enablePlayerConnectedDuringSetup();
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    PlayerSlotObserverApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(app.sawConnected());  // setup-phase player_connected buffered & replayed
}

TEST(LocalBackendIntegration, fullHandshakePresentAndScmRights) {
    FakeCubed fake;
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    PaintApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    EXPECT_EQ(fake.bufferRegisterCount(), 3);  // three framebuffers registered
    EXPECT_TRUE(fake.sawValidFds());           // each carried an fd via SCM_RIGHTS
    EXPECT_GE(fake.presentCount(), 1);         // frames were submitted
    // The app painted front-face pixel (0,0) red; front is the second face in
    // the packed strip (offset 64), and RGB565 red == 0xF800. This proves the
    // whole pipeline: app draw → pack → shared memory → cubed reads it.
    EXPECT_EQ(fake.frontFacePixel(), 0xF800);
}

// Regression: a broadcast `app.stopped` naming a *different* app must NOT tear
// down this app. cubed fans `app.stopped{X}` out to every connection, so when
// one app is stopped (e.g. by single-foreground replacement) the persistent
// launcher would otherwise suicide. With the fix, the app ignores the foreign
// stop and runs to its own natural completion (kFrames).
TEST(LocalBackendIntegration, foreignAppStoppedDoesNotShutDownApp) {
    FakeCubed fake;
    fake.enableForeignStopInjection();
    std::thread server([&] { fake.serve(); });

    ::setenv("CUBE_BACKEND", "local", 1);
    ::setenv("CUBE_HOST", fake.path().c_str(), 1);

    PaintApp app;  // name "itest"; the injected stop names "someotherapp"
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
    server.join();

    EXPECT_EQ(rc, 0);
    // Ran to completion under its own loop (not cut to ~1 frame by the stop).
    EXPECT_GE(fake.presentCount(), kFrames - 1);
}

}  // namespace
