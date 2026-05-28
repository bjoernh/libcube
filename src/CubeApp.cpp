#include "frontend/Frontend.h"

#include <cube/CubeApp.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>
#include <utility>

namespace cube {

namespace {

std::mt19937& thread_rng() noexcept {
    thread_local std::mt19937 rng{std::random_device{}()};
    return rng;
}

int random_index(int upper_exclusive) noexcept {
    if (upper_exclusive <= 0) {
        return 0;
    }
    std::uniform_int_distribution<int> dist(0, upper_exclusive - 1);
    return dist(thread_rng());
}

constexpr int clampedFps(int fps) noexcept { return std::clamp(fps, 1, 200); }

}  // namespace

CubeApp::CubeApp(std::string appName, int fps)
    : impl_(std::make_unique<detail::Frontend>()), name_(std::move(appName)),
      fps_(clampedFps(fps)) {}

CubeApp::~CubeApp() = default;

std::string_view CubeApp::name() const noexcept { return name_; }
int CubeApp::getFps() const noexcept { return fps_; }
void CubeApp::setFps(int fps) noexcept { fps_ = clampedFps(fps); }

Screen& CubeApp::screen(ScreenNumber face) noexcept { return impl_->screen(face); }
const Screen& CubeApp::screen(ScreenNumber face) const noexcept { return impl_->screen(face); }

const Params& CubeApp::params() const noexcept { return impl_->params(); }

detail::Frontend& CubeApp::frontendInternal() noexcept { return *impl_; }

// ── 3D drawing ─────────────────────────────────────────────────────────────

void CubeApp::setPixel3D(int x, int y, int z, Color c, float intensity, bool add) noexcept {
    impl_->setPixel3D(x, y, z, c, intensity, add);
}

void CubeApp::setPixel3D(Vec3i p, Color c, float intensity, bool add) noexcept {
    setPixel3D(p.x, p.y, p.z, c, intensity, add);
}

void CubeApp::setPixelSmooth3D(float x, float y, float z, Color c) noexcept {
    const float rX = x - std::floor(x);
    const float rY = y - std::floor(y);
    const float rZ = z - std::floor(z);
    const int fX = static_cast<int>(std::floor(x));
    const int fY = static_cast<int>(std::floor(y));
    const int fZ = static_cast<int>(std::floor(z));
    const int cX = static_cast<int>(std::ceil(x));
    const int cY = static_cast<int>(std::ceil(y));
    const int cZ = static_cast<int>(std::ceil(z));

    setPixel3D(fX, fY, fZ, c, (1.0F - rX) * (1.0F - rY) * (1.0F - rZ), true);
    if (rX != 0.0F) {
        setPixel3D(cX, fY, fZ, c, rX * (1.0F - rY) * (1.0F - rZ), true);
    }
    if (rY != 0.0F) {
        setPixel3D(fX, cY, fZ, c, (1.0F - rX) * rY * (1.0F - rZ), true);
    }
    if (rX != 0.0F && rY != 0.0F) {
        setPixel3D(cX, cY, fZ, c, rX * rY * (1.0F - rZ), true);
    }
    if (rZ != 0.0F) {
        setPixel3D(fX, fY, cZ, c, (1.0F - rX) * (1.0F - rY) * rZ, true);
    }
    if (rX != 0.0F && rZ != 0.0F) {
        setPixel3D(cX, fY, cZ, c, rX * (1.0F - rY) * rZ, true);
    }
    if (rY != 0.0F && rZ != 0.0F) {
        setPixel3D(fX, cY, cZ, c, (1.0F - rX) * rY * rZ, true);
    }
    if (rX != 0.0F && rY != 0.0F && rZ != 0.0F) {
        setPixel3D(cX, cY, cZ, c, rX * rY * rZ, true);
    }
}

void CubeApp::setPixelSmooth3D(Vec3f p, Color c) noexcept {
    setPixelSmooth3D(p.x, p.y, p.z, c);
}

Color CubeApp::getPixel3D(int x, int y, int z) const noexcept { return impl_->getPixel3D(x, y, z); }
Color CubeApp::getPixel3D(Vec3i p) const noexcept { return getPixel3D(p.x, p.y, p.z); }
bool CubeApp::isActivePixel3D(int x, int y, int z) const noexcept {
    return getPixel3D(x, y, z) != Color::black();
}
bool CubeApp::isActivePixel3D(Vec3i p) const noexcept { return isActivePixel3D(p.x, p.y, p.z); }

// 3D-DDA Bresenham (legacy port).
void CubeApp::drawLine3D(Vec3i start, Vec3i end, Color c) noexcept {
    Vec3i point = start;
    const Vec3i delta = end - start;
    const Vec3i inc{
        (delta.x < 0) ? -1 : 1,
        (delta.y < 0) ? -1 : 1,
        (delta.z < 0) ? -1 : 1,
    };
    const int l = std::abs(delta.x);
    const int m = std::abs(delta.y);
    const int n = std::abs(delta.z);
    const int dx = l * 2;
    const int dy = m * 2;
    const int dz = n * 2;

    if (l >= m && l >= n) {
        int e1 = dy - l;
        int e2 = dz - l;
        for (int i = 0; i < l; ++i) {
            setPixel3D(point, c);
            if (e1 > 0) {
                point.y += inc.y;
                e1 -= dx;
            }
            if (e2 > 0) {
                point.z += inc.z;
                e2 -= dx;
            }
            e1 += dy;
            e2 += dz;
            point.x += inc.x;
        }
    } else if (m >= l && m >= n) {
        int e1 = dx - m;
        int e2 = dz - m;
        for (int i = 0; i < m; ++i) {
            setPixel3D(point, c);
            if (e1 > 0) {
                point.x += inc.x;
                e1 -= dy;
            }
            if (e2 > 0) {
                point.z += inc.z;
                e2 -= dy;
            }
            e1 += dx;
            e2 += dz;
            point.y += inc.y;
        }
    } else {
        int e1 = dy - n;
        int e2 = dx - n;
        for (int i = 0; i < n; ++i) {
            setPixel3D(point, c);
            if (e1 > 0) {
                point.y += inc.y;
                e1 -= dz;
            }
            if (e2 > 0) {
                point.x += inc.x;
                e2 -= dz;
            }
            e1 += dy;
            e2 += dx;
            point.z += inc.z;
        }
    }
    setPixel3D(point, c);
}

void CubeApp::drawLine3D(int x1, int y1, int z1, int x2, int y2, int z2, Color c) noexcept {
    drawLine3D(Vec3i{x1, y1, z1}, Vec3i{x2, y2, z2}, c);
}

// ── 2D drawing (per face) ──────────────────────────────────────────────────

void CubeApp::drawLine2D(ScreenNumber face, Vec2i a, Vec2i b, Color c) noexcept {
    if (face == ScreenNumber::anyScreen) {
        return;
    }
    int x0 = a.x;
    int y0 = a.y;
    const int x1 = b.x;
    const int y1 = b.y;
    const int dx = std::abs(x1 - x0);
    const int sx = (x0 < x1) ? 1 : -1;
    const int dy = -std::abs(y1 - y0);
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    while (true) {
        setPixel3D(getPointOnScreen(face, Vec2i{x0, y0}), c);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int e2 = 2 * err;
        if (e2 > dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void CubeApp::drawCircle2D(ScreenNumber face, int x0, int y0, int r, Color c) noexcept {
    if (face == ScreenNumber::anyScreen || r < 0) {
        return;
    }
    int x = r;
    int y = 0;
    int err = 0;
    const auto plot = [&](int px, int py) noexcept {
        setPixel3D(getPointOnScreen(face, Vec2i{px, py}), c);
    };
    while (x >= y) {
        plot(x0 + x, y0 + y);
        plot(x0 + y, y0 + x);
        plot(x0 - y, y0 + x);
        plot(x0 - x, y0 + y);
        plot(x0 - x, y0 - y);
        plot(x0 - y, y0 - x);
        plot(x0 + y, y0 - x);
        plot(x0 + x, y0 - y);
        ++y;
        err += 1 + 2 * y;
        if (2 * (err - x) + 1 > 0) {
            --x;
            err += 1 - 2 * x;
        }
    }
}

void CubeApp::drawRect2D(ScreenNumber face, int x0, int y0, int x1, int y1, Color c,
                         bool filled, Color fillColor) noexcept {
    if (face == ScreenNumber::anyScreen) {
        return;
    }
    const int lo_x = std::min(x0, x1);
    const int hi_x = std::max(x0, x1);
    const int lo_y = std::min(y0, y1);
    const int hi_y = std::max(y0, y1);
    if (filled) {
        for (int y = lo_y + 1; y < hi_y; ++y) {
            for (int x = lo_x + 1; x < hi_x; ++x) {
                setPixel3D(getPointOnScreen(face, Vec2i{x, y}), fillColor);
            }
        }
    }
    drawLine2D(face, Vec2i{lo_x, lo_y}, Vec2i{hi_x, lo_y}, c);
    drawLine2D(face, Vec2i{hi_x, lo_y}, Vec2i{hi_x, hi_y}, c);
    drawLine2D(face, Vec2i{hi_x, hi_y}, Vec2i{lo_x, hi_y}, c);
    drawLine2D(face, Vec2i{lo_x, hi_y}, Vec2i{lo_x, lo_y}, c);
}

void CubeApp::drawRectCentered2D(ScreenNumber face, int x0, int y0, int w, int h, Color c,
                                 bool filled, Color fillColor) noexcept {
    const int half_w = w / 2;
    const int half_h = h / 2;
    drawRect2D(face, x0 - half_w, y0 - half_h, x0 - half_w + w, y0 - half_h + h, c, filled,
               fillColor);
}

void CubeApp::drawText(ScreenNumber face, Vec2i topLeft, Color c, std::string_view text) {
    if (face == ScreenNumber::anyScreen) {
        return;
    }
    Vec2i pos = topLeft;
    const int text_width = Font::getStringWidth(text);
    if (topLeft.x == Font::centered) {
        pos.x = (CUBE_SIZE - text_width) / 2;
    } else if (topLeft.x == Font::right) {
        pos.x = CUBE_SIZE - text_width;
    }
    if (topLeft.y == Font::centered) {
        pos.y = (CUBE_SIZE - Font::fontHeight()) / 2;
    }
    for (const char ch : text) {
        const Bitmap1bpp bitmap = Font::getBitmapFromChar(ch);
        drawBitmap1bpp(face, pos, c, bitmap);
        pos.x += Font::fontWidth();
        if (pos.x > CUBE_SIZE - Font::fontWidth()) {
            pos.y += Font::fontHeight();
            pos.x = topLeft.x;
        }
        if (pos.y > CUBE_SIZE - Font::fontHeight()) {
            break;
        }
    }
}

void CubeApp::drawBitmap1bpp(ScreenNumber face, Vec2i topLeft, Color c,
                             const Bitmap1bpp& bitmap) {
    if (face == ScreenNumber::anyScreen) {
        return;
    }
    for (const Vec2i p : bitmap) {
        setPixel3D(getPointOnScreen(face, topLeft + p), c);
    }
}

// ── Buffer ops ─────────────────────────────────────────────────────────────

void CubeApp::fillAll(Color c) noexcept {
    for (int i = 0; i < FACE_COUNT; ++i) {
        impl_->screen(static_cast<ScreenNumber>(i)).fill(c);
    }
}

void CubeApp::clear() noexcept {
    for (int i = 0; i < FACE_COUNT; ++i) {
        impl_->screen(static_cast<ScreenNumber>(i)).clear();
    }
}

void CubeApp::fade(float factor) noexcept {
    for (int i = 0; i < FACE_COUNT; ++i) {
        impl_->screen(static_cast<ScreenNumber>(i)).fade(factor);
    }
}

// ── Geometry helpers ───────────────────────────────────────────────────────

bool CubeApp::isOnSurface(Vec3i p) noexcept {
    return getScreenNumber(p) != ScreenNumber::anyScreen;
}

ScreenNumber CubeApp::getScreenNumber(Vec3i p) noexcept {
    if (p.x == 0) {
        return ScreenNumber::left;
    }
    if (p.x == VIRTUAL_CUBE_MAX_INDEX) {
        return ScreenNumber::right;
    }
    if (p.y == 0) {
        return ScreenNumber::front;
    }
    if (p.y == VIRTUAL_CUBE_MAX_INDEX) {
        return ScreenNumber::back;
    }
    if (p.z == 0) {
        return ScreenNumber::top;
    }
    if (p.z == VIRTUAL_CUBE_MAX_INDEX) {
        return ScreenNumber::bottom;
    }
    return ScreenNumber::anyScreen;
}

bool CubeApp::isOnEdge(Vec3i p) noexcept { return getEdgeNumber(p) != EdgeNumber::anyEdge; }

EdgeNumber CubeApp::getEdgeNumber(Vec3i p) noexcept {
    constexpr int kMax = VIRTUAL_CUBE_MAX_INDEX;
    if (p.x == kMax && p.y == 0) {
        return EdgeNumber::frontRight;
    }
    if (p.x == kMax && p.y == kMax) {
        return EdgeNumber::rightBack;
    }
    if (p.x == 0 && p.y == kMax) {
        return EdgeNumber::backLeft;
    }
    if (p.x == 0 && p.y == 0) {
        return EdgeNumber::leftFront;
    }
    if (p.y == 0 && p.z == 0) {
        return EdgeNumber::topFront;
    }
    if (p.x == kMax && p.z == 0) {
        return EdgeNumber::topRight;
    }
    if (p.y == kMax && p.z == 0) {
        return EdgeNumber::topBack;
    }
    if (p.x == 0 && p.z == 0) {
        return EdgeNumber::topLeft;
    }
    if (p.y == 0 && p.z == kMax) {
        return EdgeNumber::bottomFront;
    }
    if (p.x == kMax && p.z == kMax) {
        return EdgeNumber::bottomRight;
    }
    if (p.y == kMax && p.z == kMax) {
        return EdgeNumber::bottomBack;
    }
    if (p.x == 0 && p.z == kMax) {
        return EdgeNumber::bottomLeft;
    }
    return EdgeNumber::anyEdge;
}

bool CubeApp::isOnCorner(Vec3i p) noexcept {
    return getCornerNumber(p) != CornerNumber::anyCorner;
}

CornerNumber CubeApp::getCornerNumber(Vec3i p) noexcept {
    constexpr int kMax = VIRTUAL_CUBE_MAX_INDEX;
    if (p.x == kMax && p.y == 0    && p.z == 0)    { return CornerNumber::frontRightTop; }
    if (p.x == kMax && p.y == kMax && p.z == 0)    { return CornerNumber::rightBackTop; }
    if (p.x == 0    && p.y == kMax && p.z == 0)    { return CornerNumber::backLeftTop; }
    if (p.x == 0    && p.y == 0    && p.z == 0)    { return CornerNumber::leftFrontTop; }
    if (p.x == kMax && p.y == 0    && p.z == kMax) { return CornerNumber::frontRightBottom; }
    if (p.x == kMax && p.y == kMax && p.z == kMax) { return CornerNumber::rightBackBottom; }
    if (p.x == 0    && p.y == kMax && p.z == kMax) { return CornerNumber::backLeftBottom; }
    if (p.x == 0    && p.y == 0    && p.z == kMax) { return CornerNumber::leftFrontBottom; }
    return CornerNumber::anyCorner;
}

Vec3i CubeApp::getRandomPointOnScreen(ScreenNumber face) noexcept {
    constexpr int kMax = VIRTUAL_CUBE_MAX_INDEX;
    ScreenNumber chosen = face;
    if (chosen == ScreenNumber::anyScreen) {
        chosen = static_cast<ScreenNumber>(random_index(FACE_COUNT));
    }
    const int a = random_index(kMax);
    const int b = random_index(kMax);
    switch (chosen) {
    case ScreenNumber::front:  return Vec3i{a, 0, b};
    case ScreenNumber::right:  return Vec3i{kMax, a, b};
    case ScreenNumber::back:   return Vec3i{a, kMax, b};
    case ScreenNumber::left:   return Vec3i{0, a, b};
    case ScreenNumber::top:    return Vec3i{a, b, 0};
    case ScreenNumber::bottom: return Vec3i{a, b, kMax};
    case ScreenNumber::anyScreen: break;
    }
    return Vec3i{};
}

Vec3i CubeApp::getPointOnScreen(ScreenNumber face, Vec2i facePoint) noexcept {
    constexpr int kMax = VIRTUAL_CUBE_MAX_INDEX;
    const Vec2i p = facePoint + Vec2i{1, 1};
    switch (face) {
    case ScreenNumber::front:  return Vec3i{p.x, 0, p.y};
    case ScreenNumber::right:  return Vec3i{kMax, p.x, p.y};
    case ScreenNumber::back:   return Vec3i{kMax - p.x, kMax, p.y};
    case ScreenNumber::left:   return Vec3i{0, kMax - p.x, p.y};
    case ScreenNumber::top:    return Vec3i{p.x, kMax - p.y, 0};
    case ScreenNumber::bottom: return Vec3i{p.x, p.y, kMax};
    case ScreenNumber::anyScreen: break;
    }
    return Vec3i{};
}

Vec3f CubeApp::getPointOnScreen(ScreenNumber face, Vec2f facePoint) noexcept {
    constexpr auto kMaxF = static_cast<float>(VIRTUAL_CUBE_MAX_INDEX);
    const Vec2f p = facePoint + Vec2f{1.0F, 1.0F};
    switch (face) {
    case ScreenNumber::front:  return Vec3f{p.x, 0.0F, p.y};
    case ScreenNumber::right:  return Vec3f{kMaxF, p.x, p.y};
    case ScreenNumber::back:   return Vec3f{kMaxF - p.x, kMaxF, p.y};
    case ScreenNumber::left:   return Vec3f{0.0F, kMaxF - p.x, p.y};
    case ScreenNumber::top:    return Vec3f{p.x, kMaxF - p.y, 0.0F};
    case ScreenNumber::bottom: return Vec3f{p.x, p.y, kMaxF};
    case ScreenNumber::anyScreen: break;
    }
    return Vec3f{};
}

}  // namespace cube
