#pragma once

#include <cstdint>

namespace cube {

enum class Btn : std::uint8_t {
    A, B, X, Y,
    ShoulderLeft, ShoulderRight, TriggerLeft, TriggerRight,
    StickLeft, StickRight,
    DPadUp, DPadDown, DPadLeft, DPadRight,
    Start, Select, Guide
};

enum class Axis : std::uint8_t {
    LeftX, LeftY, RightX, RightY,
    TriggerLeftAnalog, TriggerRightAnalog
};

/// Lightweight handle. Safe to construct before `cube::run` starts —
/// accessors return false / 0 until the runtime binds.
class Joystick {
public:
    /// Bind this handle to a player slot (0 = Player 1). Defaults to player 0,
    /// so existing single-player apps keep compiling and behaving unchanged.
    explicit Joystick(unsigned player = 0) noexcept : player_(player) {}

    [[nodiscard]] unsigned player() const noexcept { return player_; }

    [[nodiscard]] bool isConnected() const noexcept;
    [[nodiscard]] bool isHeld(Btn b) const noexcept;
    [[nodiscard]] bool justPressed(Btn b) const noexcept;
    [[nodiscard]] bool justReleased(Btn b) const noexcept;
    [[nodiscard]] float axis(Axis a, float deadZone = 0.08F) const noexcept;
    [[nodiscard]] bool axisAtMax(Axis a) const noexcept;

private:
    unsigned player_{0};
};

}  // namespace cube
