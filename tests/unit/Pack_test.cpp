#include "frontend/Pack.h"

#include <gtest/gtest.h>

#include <array>
#include <vector>

namespace {

using cube::detail::kStripBytes;
using cube::detail::kStripHeight;
using cube::detail::kStripPixels;
using cube::detail::kStripWidth;
using cube::detail::rgb565;

TEST(Pack, dimensions) {
    EXPECT_EQ(kStripWidth, 384);
    EXPECT_EQ(kStripHeight, 64);
    EXPECT_EQ(kStripBytes, 49152U);
}

TEST(Pack, rgb565PrimaryColors) {
    EXPECT_EQ(rgb565(cube::Color::black()), 0x0000U);
    EXPECT_EQ(rgb565(cube::Color::white()), 0xFFFFU);
    EXPECT_EQ(rgb565(cube::Color::red()),   0xF800U);
    EXPECT_EQ(rgb565(cube::Color::green()), 0x07E0U);
    EXPECT_EQ(rgb565(cube::Color::blue()),  0x001FU);
}

TEST(Pack, rgb565RoundsDown) {
    // Each channel keeps its top bits only.
    EXPECT_EQ(rgb565(cube::Color(0b11111000, 0b11111100, 0b11111000)),
              static_cast<std::uint16_t>(0xFFFFU));
    EXPECT_EQ(rgb565(cube::Color(0b00000111, 0b00000011, 0b00000111)), 0x0000U);
}

TEST(Pack, faceOrderInStrip) {
    std::array<cube::Screen, 6> faces{};
    faces[0].fill(cube::Color::red());     // front
    faces[1].fill(cube::Color::green());   // right
    faces[2].fill(cube::Color::blue());    // back
    faces[3].fill(cube::Color::white());   // left
    faces[4].fill(cube::Color(120, 0, 0)); // top  → r bits truncated
    faces[5].fill(cube::Color::black());   // bottom

    std::vector<std::uint16_t> strip(kStripPixels);
    cube::detail::packStripRGB565(faces, strip);

    // Sample row 0: every face has its own 64-pixel column range.
    EXPECT_EQ(strip[0],   rgb565(cube::Color::red()));
    EXPECT_EQ(strip[64],  rgb565(cube::Color::green()));
    EXPECT_EQ(strip[128], rgb565(cube::Color::blue()));
    EXPECT_EQ(strip[192], rgb565(cube::Color::white()));
    EXPECT_EQ(strip[256], rgb565(cube::Color(120, 0, 0)));
    EXPECT_EQ(strip[320], rgb565(cube::Color::black()));

    // Stride: row N starts at N * 384.
    EXPECT_EQ(strip[1 * kStripWidth + 0],   rgb565(cube::Color::red()));
    EXPECT_EQ(strip[63 * kStripWidth + 64], rgb565(cube::Color::green()));
}

TEST(Pack, perPixelEncoding) {
    std::array<cube::Screen, 6> faces{};
    faces[0].setPixel(10, 5, cube::Color(255, 0, 0));
    faces[0].setPixel(11, 5, cube::Color(0, 255, 0));
    faces[0].setPixel(12, 5, cube::Color(0, 0, 255));

    std::vector<std::uint16_t> strip(kStripPixels);
    cube::detail::packStripRGB565(faces, strip);
    const std::size_t row5 = static_cast<std::size_t>(5) * kStripWidth;
    EXPECT_EQ(strip[row5 + 10], 0xF800U);
    EXPECT_EQ(strip[row5 + 11], 0x07E0U);
    EXPECT_EQ(strip[row5 + 12], 0x001FU);
    EXPECT_EQ(strip[row5 + 13], 0x0000U);  // untouched → black
}

TEST(Pack, undersizedBufferIsNoOp) {
    std::array<cube::Screen, 6> faces{};
    faces[0].fill(cube::Color::red());
    std::vector<std::uint16_t> strip(100, 0xDEADU);
    cube::detail::packStripRGB565(faces, strip);
    EXPECT_EQ(strip[0], 0xDEADU);
}

}  // namespace
