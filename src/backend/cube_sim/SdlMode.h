#pragma once

namespace cube::detail {

/// Which SDL-fallback presenter to use: the 3D cube simulator or the legacy
/// flat 384×64 RGB565 strip.
enum class SdlMode { Cube, Strip };

/// Default / bounds for the simulator window edge length (square window).
inline constexpr int kDefaultSimSize = 720;
inline constexpr int kMinSimSize = 128;
inline constexpr int kMaxSimSize = 4096;

/// Decide which presenter to use from the raw `CUBE_SDL_MODE` value
/// (`nullptr`/empty = unset → default Cube). The exact tokens `"cube"` and
/// `"strip"` select that mode; any other non-empty value falls back to the
/// default (Cube). When the chosen mode is Cube but OpenGL is unavailable
/// (`glAvailable == false`), downgrade to Strip so the dev path still renders.
[[nodiscard]] SdlMode chooseSdlMode(const char* env, bool glAvailable) noexcept;

/// Parse the raw `CUBE_SIM_SIZE` value into a window edge length in pixels.
/// Unset/empty, non-numeric, trailing-garbage (not fully consumed), or a
/// non-positive value → `kDefaultSimSize`. A positive integer is clamped into
/// `[kMinSimSize, kMaxSimSize]`.
[[nodiscard]] int readSimSize(const char* env) noexcept;

}  // namespace cube::detail
