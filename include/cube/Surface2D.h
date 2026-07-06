#pragma once

#include <cube/Color.h>
#include <cube/Geometry.h>
#include <cube/Screen.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace cube {

/// How a virtual 2D canvas is laid out across the six cube faces.
///
/// `sixFaces`  — 384×64: the six faces side by side in `ScreenNumber` order
///               (front, right, back, left, top, bottom), each 64×64.
/// `ringCaps`  — 256×128: rows 0–63 are the seamless horizontal ring around
///               the four side faces (canvas x wraps front→right→back→left→
///               front with no seam; y = 0 is the top rim). Rows 64–127 hold
///               the caps as plain squares: top at x 0–63, bottom at x 64–127
///               (x 128–255 of the cap rows is unused).
/// `ringPolar` — like `ringCaps`, but the cap faces sample their canvas
///               region in polar coordinates: the region's x axis is the
///               azimuth (0 = towards the front face, increasing in ring
///               direction front→right→back→left), its y axis the radius
///               (row 64 = cap centre, row 127 = rim). Horizontal motion in
///               the cap region reads as rotation on the cube, vertical
///               motion as radial expansion — swirls and radial effects
///               render correctly on the horizontal faces.
enum class SurfaceMapping : std::uint8_t { sixFaces, ringCaps, ringPolar };

/// A canvas position resolved onto a concrete face pixel.
struct FacePixel {
    ScreenNumber face{ScreenNumber::anyScreen};
    Vec2i pos{};
};

/// Maps a virtual W×H canvas onto the six 64×64 face buffers.
///
/// The mapper is deliberately independent of `CubeApp`: it operates on an
/// array of `Screen` pointers, which an app obtains from its protected
/// `screen(face)` accessor inside `loop()`:
///
///     cube::Surface2D surface{cube::SurfaceMapping::ringCaps};
///     cube::Surface2D::Screens screens{};
///     for (int f = 0; f < cube::FACE_COUNT; f++)
///         screens[f] = &screen(static_cast<cube::ScreenNumber>(f));
///     surface.blit(screens, canvas.data(), surface.size().x);
class Surface2D {
public:
    using Screens = std::array<Screen*, static_cast<std::size_t>(FACE_COUNT)>;

    explicit Surface2D(SurfaceMapping mapping);

    [[nodiscard]] SurfaceMapping mapping() const noexcept { return mapping_; }

    /// Canvas dimensions for the active mapping.
    [[nodiscard]] Vec2i size() const noexcept;

    /// Resolves a canvas position to its face pixel. Returns `nullopt` for
    /// unused canvas areas and — in `ringPolar` mode — for the cap regions,
    /// where the canvas→face relation is not one-to-one (use `blit`).
    [[nodiscard]] std::optional<FacePixel> resolve(Vec2i canvas) const noexcept;

    /// Sets a single canvas pixel. No-op where `resolve` returns `nullopt`.
    void setPixel(const Screens& screens, Vec2i canvas, Color c) const noexcept;

    /// Copies a full canvas onto the faces. `buf` is row-major `0x00RRGGBB`
    /// (the high byte is ignored), `stridePixels` is the buffer's row pitch
    /// and must be at least `size().x`. Every face pixel is written.
    void blit(const Screens& screens, const std::uint32_t* buf, int stridePixels) const noexcept;

private:
    SurfaceMapping mapping_;
    /// ringPolar only: per cap-face pixel, the source canvas index
    /// (y * canvasWidth + x). Layout: [top 64×64 row-major][bottom 64×64].
    std::vector<std::uint32_t> polarTable_;
};

}  // namespace cube
