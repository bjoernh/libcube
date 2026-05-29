// Wave A #9 assembled path — a one-frame app run under CUBE_BACKEND=sdl reads a
// parameter seeded from schema.toml (the gap that blocked Wave D apps on SDL).

#include <cube/cube.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

namespace {

namespace fs = std::filesystem;

// Reads params on its single frame, then asks to stop.
class ParamReadApp final : public cube::CubeApp {
public:
    ParamReadApp() : cube::CubeApp("schematest", 120) {}
    bool loop() override {
        speed_ = params().getFloat("speed");
        enabled_ = params().getBool("enabled");
        seen_ = true;
        return false;  // one frame, then stop
    }
    [[nodiscard]] bool seen() const { return seen_; }
    [[nodiscard]] float speed() const { return speed_; }
    [[nodiscard]] bool enabled() const { return enabled_; }

private:
    bool seen_{false};
    float speed_{-1.0F};
    bool enabled_{false};
};

TEST(SdlParams, appReadsSchemaSeededDefaultsUnderSdl) {
    std::array<char, 48> tmpl{};
    const std::string pattern = "/tmp/cube-schema-XXXXXX";
    std::memcpy(tmpl.data(), pattern.c_str(), pattern.size() + 1);
    const char* dir = ::mkdtemp(tmpl.data());
    ASSERT_NE(dir, nullptr);
    const fs::path schema = fs::path{dir} / "schema.toml";
    {
        std::ofstream f{schema};
        f << "schema_version = 1\n"
             "[params.speed]\nkey=\"speed\"\ntype=\"float\"\ndefault=0.75\n"
             "[params.enabled]\nkey=\"enabled\"\ntype=\"bool\"\ndefault=true\n";
    }

    ::setenv("SDL_VIDEODRIVER", "dummy", 1);
    ::setenv("CUBE_BACKEND", "sdl", 1);
    ::setenv("CUBE_SCHEMA_PATH", schema.c_str(), 1);

    ParamReadApp app;
    const int rc = cube::run(app);

    ::unsetenv("CUBE_BACKEND");
    ::unsetenv("CUBE_SCHEMA_PATH");
    std::error_code ec;
    fs::remove_all(dir, ec);

    EXPECT_EQ(rc, 0);
    ASSERT_TRUE(app.seen()) << "loop never ran (params().getFloat likely threw)";
    EXPECT_FLOAT_EQ(app.speed(), 0.75F);
    EXPECT_TRUE(app.enabled());
}

}  // namespace
