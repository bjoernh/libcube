#include <cube/CubeApp.h>
#include <cube/Errors.h>
#include <cube/Run.h>

#include <gtest/gtest.h>

#include <cstdlib>

namespace {

class StopApp final : public cube::CubeApp {
public:
    StopApp() : cube::CubeApp("stop", 60) {}
    bool loop() override { return false; }  // request shutdown after 1 frame
};

// Force the SDL backend to use the dummy video driver so the test can run
// in a headless environment.
class ForceSdlDummy {
public:
    ForceSdlDummy() {
        ::setenv("SDL_VIDEODRIVER", "dummy", 1);
        ::setenv("CUBE_BACKEND", "sdl", 1);
    }
    ForceSdlDummy(const ForceSdlDummy&) = delete;
    ForceSdlDummy& operator=(const ForceSdlDummy&) = delete;
    ForceSdlDummy(ForceSdlDummy&&) = delete;
    ForceSdlDummy& operator=(ForceSdlDummy&&) = delete;
    ~ForceSdlDummy() {
        ::unsetenv("CUBE_BACKEND");
        ::unsetenv("SDL_VIDEODRIVER");
    }
};

TEST(Run, sdlBackendShutsDownCleanlyOnLoopFalse) {
    const ForceSdlDummy guard;
    StopApp app;
    EXPECT_EQ(cube::run(app), 0);
}

TEST(Run, unknownBackendThrowsConfigError) {
    ::setenv("CUBE_BACKEND", "what-the-heck", 1);
    StopApp app;
    EXPECT_THROW(cube::run(app), cube::ConfigError);
    ::unsetenv("CUBE_BACKEND");
}

TEST(Run, legacyTcpUriThrowsConfigError) {
    ::setenv("CUBE_HOST", "tcp://127.0.0.1:2017", 1);
    ::unsetenv("CUBE_BACKEND");
    StopApp app;
    EXPECT_THROW(cube::run(app), cube::ConfigError);
    ::unsetenv("CUBE_HOST");
}

TEST(Run, remoteRequiresFrameHost) {
    ::setenv("CUBE_BACKEND", "remote", 1);
    ::setenv("CUBE_HOST", "/tmp/dummy.sock", 1);
    ::unsetenv("CUBE_FRAME_HOST");
    StopApp app;
    EXPECT_THROW(cube::run(app), cube::ConfigError);
    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_HOST");
}

}  // namespace
