#include <cube/Color.h>

#include <algorithm>
#include <cmath>
#include <ostream>
#include <random>

namespace cube {

namespace {

constexpr int kMax8 = 255;

std::uint8_t saturating_add(std::uint8_t a, std::uint8_t b) noexcept {
    const int sum = static_cast<int>(a) + static_cast<int>(b);
    return static_cast<std::uint8_t>(std::min(sum, kMax8));
}

std::uint8_t saturating_sub(std::uint8_t a, std::uint8_t b) noexcept {
    const int diff = static_cast<int>(a) - static_cast<int>(b);
    return static_cast<std::uint8_t>(std::max(diff, 0));
}

std::uint8_t saturating_scale(std::uint8_t a, float f) noexcept {
    const float scaled = static_cast<float>(a) * f;
    if (std::isnan(scaled) || scaled <= 0.0F) {
        return 0;
    }
    if (scaled >= static_cast<float>(kMax8)) {
        return static_cast<std::uint8_t>(kMax8);
    }
    return static_cast<std::uint8_t>(scaled);
}

std::mt19937& thread_rng() noexcept {
    thread_local std::mt19937 rng{std::random_device{}()};
    return rng;
}

std::uint8_t random_byte() noexcept {
    std::uniform_int_distribution<int> dist(0, kMax8);
    return static_cast<std::uint8_t>(dist(thread_rng()));
}

float wrap_hue(float h) noexcept {
    constexpr float k360 = 360.0F;
    float wrapped = std::fmod(h, k360);
    if (wrapped < 0.0F) {
        wrapped += k360;
    }
    return wrapped;
}

}  // namespace

Color Color::fromHSV(float h, float s, float v) noexcept {
    const float clamped_s = std::clamp(s, 0.0F, 1.0F);
    const float clamped_v = std::clamp(v, 0.0F, 1.0F);

    if (clamped_s == 0.0F) {
        const auto grey = static_cast<std::uint8_t>(clamped_v * static_cast<float>(kMax8));
        return {grey, grey, grey};
    }

    const float sector = wrap_hue(h) / 60.0F;
    const auto i = static_cast<int>(std::floor(sector));
    const float f = sector - static_cast<float>(i);
    const float p = clamped_v * (1.0F - clamped_s);
    const float q = clamped_v * (1.0F - clamped_s * f);
    const float t = clamped_v * (1.0F - clamped_s * (1.0F - f));

    const auto scale = [](float x) noexcept {
        return static_cast<std::uint8_t>(std::clamp(x, 0.0F, 1.0F) * static_cast<float>(kMax8));
    };

    switch (i % 6) {
    case 0:
        return {scale(clamped_v), scale(t), scale(p)};
    case 1:
        return {scale(q), scale(clamped_v), scale(p)};
    case 2:
        return {scale(p), scale(clamped_v), scale(t)};
    case 3:
        return {scale(p), scale(q), scale(clamped_v)};
    case 4:
        return {scale(t), scale(p), scale(clamped_v)};
    default:
        return {scale(clamped_v), scale(p), scale(q)};
    }
}

Color& Color::operator+=(const Color& rhs) noexcept {
    r_ = saturating_add(r_, rhs.r_);
    g_ = saturating_add(g_, rhs.g_);
    b_ = saturating_add(b_, rhs.b_);
    return *this;
}

Color& Color::operator-=(const Color& rhs) noexcept {
    r_ = saturating_sub(r_, rhs.r_);
    g_ = saturating_sub(g_, rhs.g_);
    b_ = saturating_sub(b_, rhs.b_);
    return *this;
}

Color& Color::operator*=(float factor) noexcept {
    r_ = saturating_scale(r_, factor);
    g_ = saturating_scale(g_, factor);
    b_ = saturating_scale(b_, factor);
    return *this;
}

Color Color::random() noexcept { return {random_byte(), random_byte(), random_byte()}; }
Color Color::randomRed() noexcept { return {random_byte(), 0, 0}; }
Color Color::randomGreen() noexcept { return {0, random_byte(), 0}; }
Color Color::randomBlue() noexcept { return {0, 0, random_byte()}; }

std::ostream& operator<<(std::ostream& out, const Color& c) {
    out << "RGB(" << static_cast<int>(c.r()) << ',' << static_cast<int>(c.g()) << ','
        << static_cast<int>(c.b()) << ')';
    return out;
}

}  // namespace cube
