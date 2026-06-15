#include "InputState.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace cube::detail {

namespace {

[[nodiscard]] std::size_t idx(Btn button) noexcept { return static_cast<std::size_t>(button); }
[[nodiscard]] std::size_t idx(Axis axis) noexcept { return static_cast<std::size_t>(axis); }

}  // namespace

std::optional<Btn> btnFromWireName(std::string_view name) noexcept {
    // Canonical gamepad vocabulary emitted by cubed's tier-1 profile layer
    // (cube/crates/cube-input/src/canonical.rs). The D-pad is folded upstream
    // (from a hat or stick axis, per the device profile) and arrives here as the
    // canonical *buttons* "up"/"down"/"left"/"right" — NOT as a raw hat axis.
    // The "btn_dpad_*" spellings are accepted as aliases (cube-input from_wire).
    static constexpr std::array<std::pair<std::string_view, Btn>, 21> kTable{{
        {"btn_a", Btn::A},
        {"btn_b", Btn::B},
        {"btn_x", Btn::X},
        {"btn_y", Btn::Y},
        {"btn_tl", Btn::ShoulderLeft},
        {"btn_tr", Btn::ShoulderRight},
        {"btn_tl2", Btn::TriggerLeft},
        {"btn_tr2", Btn::TriggerRight},
        {"btn_thumbl", Btn::StickLeft},
        {"btn_thumbr", Btn::StickRight},
        {"btn_start", Btn::Start},
        {"btn_select", Btn::Select},
        {"btn_mode", Btn::Guide},
        {"up", Btn::DPadUp},
        {"down", Btn::DPadDown},
        {"left", Btn::DPadLeft},
        {"right", Btn::DPadRight},
        {"btn_dpad_up", Btn::DPadUp},
        {"btn_dpad_down", Btn::DPadDown},
        {"btn_dpad_left", Btn::DPadLeft},
        {"btn_dpad_right", Btn::DPadRight},
    }};
    for (const auto& [wire, btn] : kTable) {
        if (name == wire) {
            return btn;
        }
    }
    return std::nullopt;
}

std::optional<Axis> axisFromWireName(std::string_view name) noexcept {
    static constexpr std::array<std::pair<std::string_view, Axis>, 6> kTable{{
        {"abs_x", Axis::LeftX},
        {"abs_y", Axis::LeftY},
        {"abs_rx", Axis::RightX},
        {"abs_ry", Axis::RightY},
        {"abs_z", Axis::TriggerLeftAnalog},
        {"abs_rz", Axis::TriggerRightAnalog},
    }};
    for (const auto& [wire, axis] : kTable) {
        if (name == wire) {
            return axis;
        }
    }
    return std::nullopt;
}

void InputState::setConnected(bool connected) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    connected_ = connected;
}

void InputState::feedButton(Btn button, bool down) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t i = idx(button);
    if (down && !held_.test(i)) {
        pendingPressed_.set(i);
    } else if (!down && held_.test(i)) {
        pendingReleased_.set(i);
    }
    held_.set(i, down);
}

void InputState::feedAxis(Axis axis, float value) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    axes_.at(idx(axis)) = value;
}

void InputState::feedHatX(int value) noexcept {
    feedButton(Btn::DPadLeft, value < 0);
    feedButton(Btn::DPadRight, value > 0);
}

void InputState::feedHatY(int value) noexcept {
    feedButton(Btn::DPadUp, value < 0);  // evdev: up is negative
    feedButton(Btn::DPadDown, value > 0);
}

void InputState::clearEdges() noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    pendingPressed_.reset();
    pendingReleased_.reset();
}

void InputState::latch() noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    justPressed_ = pendingPressed_;
    justReleased_ = pendingReleased_;
    pendingPressed_.reset();
    pendingReleased_.reset();
}

bool InputState::connected() const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

bool InputState::held(Btn button) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    return held_.test(idx(button));
}

bool InputState::justPressed(Btn button) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    return justPressed_.test(idx(button));
}

bool InputState::justReleased(Btn button) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    return justReleased_.test(idx(button));
}

float InputState::axis(Axis axis, float deadZone) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    const float v = axes_.at(idx(axis));
    return std::fabs(v) < deadZone ? 0.0F : v;
}

InputState& globalInput(unsigned player) noexcept {
    // One InputState per player slot (cube-gamepad: max_players, default 8).
    // Out-of-range slots fold to player 0 so the accessor is always safe.
    static constexpr unsigned kMaxPlayers = 8;
    static std::array<InputState, kMaxPlayers> instances;
    return instances[player < kMaxPlayers ? player : 0];
}

}  // namespace cube::detail
