#include <cube/Screen.h>

#include <algorithm>

namespace cube {

namespace {

std::size_t indexOf(int x, int y) noexcept {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(Screen::kSize)
           + static_cast<std::size_t>(x);
}

}  // namespace

Screen::Screen() noexcept = default;

void Screen::setPixel(int x, int y, Color c) noexcept {
    if (!inBounds(x, y)) {
        return;
    }
    pixels_[indexOf(x, y)] = c;
}

void Screen::setPixel(Vec2i p, Color c) noexcept { setPixel(p.x, p.y, c); }

Color Screen::getPixel(int x, int y) const noexcept {
    if (!inBounds(x, y)) {
        return Color::black();
    }
    return pixels_[indexOf(x, y)];
}

Color Screen::getPixel(Vec2i p) const noexcept { return getPixel(p.x, p.y); }

void Screen::clear() noexcept { pixels_.fill(Color::black()); }

void Screen::fill(Color c) noexcept { pixels_.fill(c); }

void Screen::fade(float factor) noexcept {
    std::transform(pixels_.begin(), pixels_.end(), pixels_.begin(),
                   [factor](Color px) noexcept { return px * factor; });
}

const Color* Screen::row(int y) const noexcept {
    if (y < 0 || y >= kSize) {
        return nullptr;
    }
    return &pixels_[indexOf(0, y)];
}

Color* Screen::row(int y) noexcept {
    if (y < 0 || y >= kSize) {
        return nullptr;
    }
    return &pixels_[indexOf(0, y)];
}

}  // namespace cube
