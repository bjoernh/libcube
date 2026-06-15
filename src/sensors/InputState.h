#pragma once

#include <cube/Joystick.h>

#include <array>
#include <bitset>
#include <cstddef>
#include <mutex>
#include <optional>
#include <string_view>

namespace cube::detail {

inline constexpr std::size_t kBtnCount = 17;   // Btn::A .. Btn::Guide
inline constexpr std::size_t kAxisCount = 6;   // Axis::LeftX .. Axis::TriggerRightAnalog

// ── cubed wire-code → enum mapping ──────────────────────────────────────────
// cubed emits the canonical gamepad vocabulary from its tier-1 profile layer
// (cube/crates/cube-input/src/canonical.rs): face/shoulder/etc. buttons as
// "btn_*", analog axes as "abs_*", and the D-pad as the canonical *buttons*
// "up"/"down"/"left"/"right" (the profile folds a hat or stick axis into them
// upstream — a raw abs_hat0x/y no longer reaches apps). feedHat* remains for the
// in-process SDL backend, which still sees a real hat.

/// Maps a cubed button wire name ("btn_a", "btn_tl", "btn_mode", "down", …) to a
/// Btn. btn_mode maps to Btn::Guide; "up"/"down"/"left"/"right" (and the
/// btn_dpad_* aliases) map to the D-pad. Returns nullopt for names libcube does
/// not model (mouse buttons, …).
[[nodiscard]] std::optional<Btn> btnFromWireName(std::string_view name) noexcept;

/// Maps a cubed analog-axis wire name ("abs_x", "abs_rx", …) to an Axis. Hat
/// axes (abs_hat0x/y) are *not* returned here — they drive the D-pad buttons.
[[nodiscard]] std::optional<Axis> axisFromWireName(std::string_view name) noexcept;

/// Thread-safe joystick state with an event-accumulated, frame-latched edge
/// model: feed* calls accumulate held-state and press/release edges as they
/// arrive (from the SDL poll loop or cubed input.* events on the I/O thread);
/// latch() runs once per frame on the render thread to publish justPressed /
/// justReleased and clear the accumulators. This captures sub-frame presses
/// that a frame-to-frame held-state diff would miss.
class InputState {
public:
    InputState() = default;

    void setConnected(bool connected) noexcept;
    /// Apply a button transition. A down when not already held latches a
    /// "pressed" edge; an up when held latches a "released" edge.
    void feedButton(Btn button, bool down) noexcept;
    void feedAxis(Axis axis, float value) noexcept;
    /// Apply a hat-axis value (abs_hat0x/y: -1, 0, +1) to the D-pad buttons.
    void feedHatX(int value) noexcept;
    void feedHatY(int value) noexcept;
    /// Drop accumulated edges (cubed input.dropped) — held state is left for
    /// the next snapshot to correct.
    void clearEdges() noexcept;

    /// Publish the accumulated edges for this frame and clear the accumulators.
    void latch() noexcept;

    [[nodiscard]] bool connected() const noexcept;
    [[nodiscard]] bool held(Btn button) const noexcept;
    [[nodiscard]] bool justPressed(Btn button) const noexcept;
    [[nodiscard]] bool justReleased(Btn button) const noexcept;
    [[nodiscard]] float axis(Axis axis, float deadZone) const noexcept;

private:
    mutable std::mutex mutex_;
    bool connected_{false};
    std::bitset<kBtnCount> held_;
    std::bitset<kBtnCount> pendingPressed_;
    std::bitset<kBtnCount> pendingReleased_;
    std::bitset<kBtnCount> justPressed_;
    std::bitset<kBtnCount> justReleased_;
    std::array<float, kAxisCount> axes_{};
};

/// The process-global per-player InputState the backends feed and the Joystick
/// handle reads. One instance per player slot (0 = Player 1), each defaulting
/// to disconnected / all-zero so a Joystick constructed before cube::run sees
/// safe values. `player` defaults to 0; out-of-range slots fold to player 0.
[[nodiscard]] InputState& globalInput(unsigned player = 0) noexcept;

}  // namespace cube::detail
