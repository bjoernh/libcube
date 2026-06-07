#pragma once

#include <cstdint>
#include <vector>

namespace cube::detail {

/// Build an RGBA8 grid-overlay texture for the LED-cube look. The image is a
/// square of `cells * cellPx` texels. A texel belongs to a grid line — and is
/// rendered as opaque black `(0, 0, 0, 255)` — when it lies within
/// `lineWidthPx` texels of the start (top/left edge) of its cell, i.e. when
/// `(px % cellPx) < lineWidthPx` or `(py % cellPx) < lineWidthPx`. All other
/// texels are fully transparent `(0, 0, 0, 0)`. Drawn over a face with alpha
/// blending, this yields the dark seams between LEDs.
///
/// `lineWidthPx` is clamped to `[0, cellPx]`. Returns an empty vector when
/// `cells <= 0` or `cellPx <= 0`. Output length is `cells*cellPx*cells*cellPx*4`.
[[nodiscard]] std::vector<std::uint8_t> makeLedGridTexture(int cells, int cellPx,
                                                           int lineWidthPx) noexcept;

}  // namespace cube::detail
