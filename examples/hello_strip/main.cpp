#include <cube/cube.h>

#include <cmath>

namespace {

class HelloStrip final : public cube::CubeApp {
public:
    HelloStrip() : cube::CubeApp("hello_strip", 30) {}

    bool loop() override {
        ++frame_;
        const float t = static_cast<float>(frame_) * 4.0F;
        for (int z = 0; z < cube::CUBE_SIZE; ++z) {
            for (int x = 0; x < cube::CUBE_SIZE; ++x) {
                const float hue = std::fmod(t + static_cast<float>(x + z) * 5.0F, 360.0F);
                screen(cube::ScreenNumber::front).setPixel(x, z, cube::Color::fromHSV(hue, 1.0F, 1.0F));
            }
        }
        return frame_ < kMaxFrames;
    }

private:
    int frame_{0};
    static constexpr int kMaxFrames = 90;  // bounded run for CI / smoke test
};

}  // namespace

int main() {
    HelloStrip app;
    return cube::run(app);
}
