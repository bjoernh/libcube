#include <cube/Surface2D.h>

#include <cmath>

namespace cube {

namespace {

constexpr int kFace = CUBE_SIZE;        // 64
constexpr int kRingW = 4 * kFace;       // 256
constexpr int kRingH = kFace;           // 64
constexpr int kCanvasH = 2 * kFace;     // 128

constexpr Color toColor(std::uint32_t c) noexcept {
    return {static_cast<std::uint8_t>(c >> 16), static_cast<std::uint8_t>(c >> 8),
            static_cast<std::uint8_t>(c)};
}

/// Azimuth/radius → cap-region canvas position for one cap face pixel.
/// On the top face the direction towards the front face is +fy, towards the
/// right face +fx; on the bottom face the front is -fy (the caps are viewed
/// from opposite sides, so the ring direction mirrors). Angle 0 points at the
/// front face and increases in ring direction (front→right→back→left).
std::uint32_t polarSource(bool top, int fx, int fy) noexcept {
    constexpr double kCentre = (kFace - 1) / 2.0;  // 31.5
    const double dx = fx - kCentre;
    const double dy = fy - kCentre;
    const double angle = top ? std::atan2(dx, dy) : std::atan2(dx, -dy);
    constexpr double kTau = 6.283185307179586;
    double turn = angle / kTau;                    // [-0.5, 0.5]
    if (turn < 0.0) turn += 1.0;                   // [0, 1)
    int cx = static_cast<int>(turn * kFace);       // angle → region column
    if (cx >= kFace) cx = kFace - 1;
    const double radius = std::sqrt(dx * dx + dy * dy) / (kFace / 2.0);  // rim ≈ 1
    int cy = static_cast<int>(radius * kFace);     // radius → region row
    if (cy >= kFace) cy = kFace - 1;
    const int canvasX = (top ? 0 : kFace) + cx;
    const int canvasY = kRingH + cy;
    return static_cast<std::uint32_t>(canvasY * kRingW + canvasX);
}

}  // namespace

Surface2D::Surface2D(SurfaceMapping mapping) : mapping_(mapping) {
    if (mapping_ == SurfaceMapping::ringPolar) {
        polarTable_.reserve(static_cast<std::size_t>(2 * kFace * kFace));
        for (int cap = 0; cap < 2; cap++) {
            for (int fy = 0; fy < kFace; fy++) {
                for (int fx = 0; fx < kFace; fx++) {
                    polarTable_.push_back(polarSource(cap == 0, fx, fy));
                }
            }
        }
    }
}

Vec2i Surface2D::size() const noexcept {
    if (mapping_ == SurfaceMapping::sixFaces) {
        return {FACE_COUNT * kFace, kFace};
    }
    return {kRingW, kCanvasH};
}

std::optional<FacePixel> Surface2D::resolve(Vec2i canvas) const noexcept {
    const int x = canvas.x;
    const int y = canvas.y;
    if (x < 0 || y < 0 || x >= size().x || y >= size().y) {
        return std::nullopt;
    }
    if (mapping_ == SurfaceMapping::sixFaces) {
        return FacePixel{static_cast<ScreenNumber>(x / kFace), {x % kFace, y}};
    }
    if (y < kRingH) {  // the seamless ring: front, right, back, left
        return FacePixel{static_cast<ScreenNumber>(x / kFace), {x % kFace, y}};
    }
    if (mapping_ == SurfaceMapping::ringPolar || x >= 2 * kFace) {
        return std::nullopt;  // polar caps are not one-to-one; x 128+ unused
    }
    const bool top = x < kFace;
    return FacePixel{top ? ScreenNumber::top : ScreenNumber::bottom,
                     {x % kFace, y - kRingH}};
}

void Surface2D::setPixel(const Screens& screens, Vec2i canvas, Color c) const noexcept {
    const auto fp = resolve(canvas);
    if (!fp) {
        return;
    }
    Screen* screen = screens[static_cast<std::size_t>(faceIndex(fp->face))];
    if (screen != nullptr) {
        screen->setPixel(fp->pos, c);
    }
}

void Surface2D::blit(const Screens& screens, const std::uint32_t* buf,
                     int stridePixels) const noexcept {
    if (buf == nullptr || stridePixels < size().x) {
        return;
    }
    const int sideFaces = (mapping_ == SurfaceMapping::sixFaces) ? FACE_COUNT : 4;
    for (int f = 0; f < sideFaces; f++) {
        Screen* screen = screens[static_cast<std::size_t>(f)];
        if (screen == nullptr) {
            continue;
        }
        for (int y = 0; y < kFace; y++) {
            Color* row = screen->row(y);
            const std::uint32_t* src = buf + static_cast<std::ptrdiff_t>(y) * stridePixels +
                                       static_cast<std::ptrdiff_t>(f) * kFace;
            for (int x = 0; x < kFace; x++) {
                row[x] = toColor(src[x]);
            }
        }
    }
    if (mapping_ == SurfaceMapping::sixFaces) {
        return;
    }

    const std::array<Screen*, 2> caps = {
        screens[faceIndex(ScreenNumber::top)],
        screens[faceIndex(ScreenNumber::bottom)],
    };
    for (int cap = 0; cap < 2; cap++) {
        Screen* screen = caps[static_cast<std::size_t>(cap)];
        if (screen == nullptr) {
            continue;
        }
        for (int fy = 0; fy < kFace; fy++) {
            Color* row = screen->row(fy);
            for (int fx = 0; fx < kFace; fx++) {
                std::ptrdiff_t src;
                if (mapping_ == SurfaceMapping::ringCaps) {
                    src = static_cast<std::ptrdiff_t>(kRingH + fy) * stridePixels +
                          cap * kFace + fx;
                } else {  // ringPolar: precomputed gather table
                    const auto idx = polarTable_[static_cast<std::size_t>(
                        (cap * kFace + fy) * kFace + fx)];
                    // table stores canvas-relative index; honour caller stride
                    src = static_cast<std::ptrdiff_t>(idx / kRingW) * stridePixels + idx % kRingW;
                }
                row[fx] = toColor(buf[src]);
            }
        }
    }
}

}  // namespace cube
