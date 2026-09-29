// Cube test pattern for the libcube API (matches the visuals of the classic
// matrixserver CubeTestApp).
//
// Reproduces the original visuals: a red line sweeping along Z and a blue line
// sweeping along X on the bottom face (y = 0), plus a centered label on each of
// the six faces. The legacy app subclassed `CubeApplication`, called `render()`
// at the end of `loop()`, and `start()`ed it from `main`; here `cube::run`
// drives the loop and presents each frame, and the backend is chosen from the
// environment (LocalBackend → cubed on the hardware, SdlBackend locally).
#include <cube/cube.h>

namespace {

class CubeTest final : public cube::CubeApp {
public:
    // App id is alphanumeric ("cubetest", not "cube_test"): cubed escapes
    // non-alphanumeric bytes in the systemd instance name as \xHH, and its
    // polkit rule only authorizes cube-app@[A-Za-z0-9._-]+.service — so an
    // underscore would make the launch fail polkit authorization.
    CubeTest() : cube::CubeApp("cubetest", 30) {}

    bool loop() override {
        using cube::Color;
        using cube::Font;
        using cube::ScreenNumber;
        using cube::Vec2i;
        using cube::Vec3i;

        clear();

        constexpr int kMax = cube::CUBE_MAX_INDEX;  // 63
        const int phase = loopCount_ % cube::CUBE_SIZE;

        // Red line sweeping in Z, blue line sweeping in X, both on the bottom
        // face (y = 0) — the legacy CubeTest pattern.
        const int z = kMax - phase;
        drawLine3D(Vec3i{0, 0, z}, Vec3i{kMax, 0, z}, Color::red());
        const int x = phase;
        drawLine3D(Vec3i{x, 0, kMax}, Vec3i{x, 0, 0}, Color::blue());

        // Centered label on each face.
        const Vec2i centered{Font::centered, Font::centered};
        drawText(ScreenNumber::front, centered, Color::white(), "Screen 0 front");
        drawText(ScreenNumber::right, centered, Color::white(), "Screen 1 right");
        drawText(ScreenNumber::back, centered, Color::white(), "Screen 2 back");
        drawText(ScreenNumber::left, centered, Color::white(), "Screen 3 left");
        drawText(ScreenNumber::top, centered, Color::white(), "Screen 4 top");
        drawText(ScreenNumber::bottom, centered, Color::white(), "Screen 5 bottom");

        ++loopCount_;
        return true;
    }

private:
    int loopCount_{0};
};

}  // namespace

int main() {
    CubeTest app;
    return cube::run(app);
}
