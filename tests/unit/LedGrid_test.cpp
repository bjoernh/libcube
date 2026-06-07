// RGBA grid-overlay texture for the LED-cube look.

#include "backend/cube_sim/LedGrid.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using cube::detail::makeLedGridTexture;

// Returns the RGBA quad at texel (px,py) for a `edge`-wide image.
struct Rgba {
    std::uint8_t r, g, b, a;
};
Rgba texel(const std::vector<std::uint8_t>& img, int edge, int px, int py) {
    const std::size_t i = (static_cast<std::size_t>(py) * static_cast<std::size_t>(edge) +
                           static_cast<std::size_t>(px)) *
                          4U;
    return {img[i], img[i + 1U], img[i + 2U], img[i + 3U]};
}

TEST(LedGrid, sizeMatchesDimensions) {
    const int cells = 3;
    const int cellPx = 4;
    const auto img = makeLedGridTexture(cells, cellPx, 1);
    const std::size_t edge = static_cast<std::size_t>(cells * cellPx);
    EXPECT_EQ(img.size(), edge * edge * 4U);
}

TEST(LedGrid, lineTexelsAreOpaqueBlack) {
    const int cells = 2;
    const int cellPx = 4;
    const int edge = cells * cellPx;
    const auto img = makeLedGridTexture(cells, cellPx, 1);
    ASSERT_EQ(img.size(), static_cast<std::size_t>(edge) * static_cast<std::size_t>(edge) * 4U);

    // (0,0): start of cell in both axes → line.
    // (4,2): px%4==0 → vertical line at 2nd cell.
    // (1,0): py%4==0 → horizontal line.
    for (const auto& [px, py] : std::vector<std::pair<int, int>>{{0, 0}, {4, 2}, {1, 0}}) {
        const Rgba t = texel(img, edge, px, py);
        EXPECT_EQ(t.r, 0) << "px=" << px << " py=" << py;
        EXPECT_EQ(t.g, 0);
        EXPECT_EQ(t.b, 0);
        EXPECT_EQ(t.a, 255) << "px=" << px << " py=" << py;
    }
}

TEST(LedGrid, interiorTexelsAreTransparent) {
    const int cells = 2;
    const int cellPx = 4;
    const int edge = cells * cellPx;
    const auto img = makeLedGridTexture(cells, cellPx, 1);
    ASSERT_EQ(img.size(), static_cast<std::size_t>(edge) * static_cast<std::size_t>(edge) * 4U);

    // Interior texels: both px%4 and py%4 are >= lineWidth(1).
    for (const auto& [px, py] : std::vector<std::pair<int, int>>{{2, 2}, {3, 1}, {6, 7}}) {
        const Rgba t = texel(img, edge, px, py);
        EXPECT_EQ(t.a, 0) << "px=" << px << " py=" << py;
    }
}

TEST(LedGrid, invalidDimensionsReturnEmpty) {
    EXPECT_TRUE(makeLedGridTexture(0, 4, 1).empty());
    EXPECT_TRUE(makeLedGridTexture(4, 0, 1).empty());
    EXPECT_TRUE(makeLedGridTexture(-2, 4, 1).empty());
}

}  // namespace
