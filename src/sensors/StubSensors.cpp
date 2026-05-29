// Wave A safe-default sensor stubs (spec §3.6: lightweight handles whose
// accessors return safe defaults until the runtime binds them).
//
// Real backends will replace these in later cycles:
//   - Joystick → SDL2 joystick subsystem (SdlBackend) / cubed input events.
//   - Imu      → Linux IIO sysfs reader / macOS no-op.
//   - Audio    → SDL2 audio / CoreAudio via SDL.
//   - Midi     → RtMidi.
//   - Players::selectMenu → in-loop draw routine driving the app.

#include <cube/Audio.h>
#include <cube/CubeApp.h>
#include <cube/Imu.h>
#include <cube/Joystick.h>
#include <cube/Midi.h>
#include <cube/Players.h>

namespace cube {

// These methods are intentionally instance members (part of the public API
// surface) even though the Wave A stub bodies ignore `this`. They will read
// from the process-global runtime once the real backends bind them, so the
// convert-to-static lint would be actively wrong here.
// NOLINTBEGIN(readability-convert-member-functions-to-static)

// ── Imu ─────────────────────────────────────────────────────────────────────
// Linux uses the real IIO reader in Imu.cpp; only non-Linux gets the stub.
#if !defined(__linux__)
bool  Imu::isAvailable() const noexcept { return false; }
Vec3f Imu::acceleration() const noexcept { return {}; }
Vec3f Imu::gyroscope() const noexcept { return {}; }
Vec3i Imu::cubeAccIntersect() const noexcept { return {}; }
#endif

// ── Speaker ─────────────────────────────────────────────────────────────────
void Speaker::play(std::span<const std::int16_t> /*pcm*/, int /*sampleRate*/) {}
void Speaker::playFile(const std::filesystem::path& /*wav*/) {}
void Speaker::stop() noexcept {}

// ── Midi ────────────────────────────────────────────────────────────────────
bool Midi::isAvailable() const noexcept { return false; }
bool Midi::poll(Event& /*out*/) noexcept { return false; }

// NOLINTEND(readability-convert-member-functions-to-static)

// ── Players::selectMenu (Wave A no-op: returns default 1 player) ───────────
namespace players {
SelectResult selectMenu(CubeApp& /*app*/, int min, int /*max*/, Color /*highlight*/) {
    return SelectResult{.count = min, .cancelled = false};
}
}  // namespace players

}  // namespace cube
