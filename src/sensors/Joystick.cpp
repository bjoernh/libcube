#include "InputState.h"

#include <cube/Joystick.h>

#include <cmath>

namespace cube {

// The Joystick handle is a thin view over the process-global InputState, which
// the active backend (SDL poll loop or cubed input.* events) feeds and latches
// once per frame. See src/sensors/InputState.h.

namespace {
constexpr float kAxisMaxThreshold = 0.99F;
}  // namespace

// These read the process-global InputState rather than `this`, but they are
// part of the public instance API and cannot be static.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
bool Joystick::isConnected() const noexcept { return detail::globalInput(player_).connected(); }
bool Joystick::isHeld(Btn b) const noexcept { return detail::globalInput(player_).held(b); }
bool Joystick::justPressed(Btn b) const noexcept {
    return detail::globalInput(player_).justPressed(b);
}
bool Joystick::justReleased(Btn b) const noexcept {
    return detail::globalInput(player_).justReleased(b);
}
float Joystick::axis(Axis a, float deadZone) const noexcept {
    return detail::globalInput(player_).axis(a, deadZone);
}
bool Joystick::axisAtMax(Axis a) const noexcept {
    return std::fabs(detail::globalInput(player_).axis(a, 0.0F)) >= kAxisMaxThreshold;
}
// NOLINTEND(readability-convert-member-functions-to-static)

}  // namespace cube
