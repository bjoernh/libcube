#pragma once

#include <cstdint>

namespace cube {

enum class Btn : std::uint8_t {
    A, B, X, Y,
    ShoulderLeft, ShoulderRight, TriggerLeft, TriggerRight,
    StickLeft, StickRight,
    DPadUp, DPadDown, DPadLeft, DPadRight
};

enum class Axis : std::uint8_t {
    LeftX, LeftY, RightX, RightY,
    TriggerLeftAnalog, TriggerRightAnalog
};

/// Lightweight handle. Safe to construct before `cube::run` starts —
/// accessors return false / 0 until the runtime binds.
class Joystick {
public:
    Joystick() noexcept = default;

    [[nodiscard]] bool isConnected() const noexcept;
    [[nodiscard]] bool isHeld(Btn b) const noexcept;
    [[nodiscard]] bool justPressed(Btn b) const noexcept;
    [[nodiscard]] bool justReleased(Btn b) const noexcept;
    [[nodiscard]] float axis(Axis a, float deadZone = 0.08F) const noexcept;
    [[nodiscard]] bool axisAtMax(Axis a) const noexcept;
};

}  // namespace cube
