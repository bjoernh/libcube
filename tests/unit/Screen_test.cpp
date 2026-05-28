#include <cube/Screen.h>

#include <gtest/gtest.h>

namespace {

TEST(Screen, defaultIsAllBlack) {
    const cube::Screen s;
    for (int y = 0; y < cube::Screen::kSize; ++y) {
        for (int x = 0; x < cube::Screen::kSize; ++x) {
            EXPECT_EQ(s.getPixel(x, y), cube::Color::black());
        }
    }
}

TEST(Screen, setAndGetPixel) {
    cube::Screen s;
    s.setPixel(10, 20, cube::Color::red());
    EXPECT_EQ(s.getPixel(10, 20), cube::Color::red());
    EXPECT_EQ(s.getPixel(0, 0),   cube::Color::black());
}

TEST(Screen, outOfBoundsWriteIsNoOp) {
    cube::Screen s;
    s.setPixel(-1, 0, cube::Color::red());
    s.setPixel(0, -1, cube::Color::red());
    s.setPixel(64, 0, cube::Color::red());
    s.setPixel(0, 64, cube::Color::red());
    for (int y = 0; y < cube::Screen::kSize; ++y) {
        for (int x = 0; x < cube::Screen::kSize; ++x) {
            EXPECT_EQ(s.getPixel(x, y), cube::Color::black());
        }
    }
}

TEST(Screen, outOfBoundsReadReturnsBlack) {
    cube::Screen s;
    s.fill(cube::Color::white());
    EXPECT_EQ(s.getPixel(-1, 0),  cube::Color::black());
    EXPECT_EQ(s.getPixel(0, -1),  cube::Color::black());
    EXPECT_EQ(s.getPixel(64, 0),  cube::Color::black());
    EXPECT_EQ(s.getPixel(0, 64),  cube::Color::black());
}

TEST(Screen, fillSetsAllPixels) {
    cube::Screen s;
    s.fill(cube::Color::green());
    for (int y = 0; y < cube::Screen::kSize; ++y) {
        for (int x = 0; x < cube::Screen::kSize; ++x) {
            EXPECT_EQ(s.getPixel(x, y), cube::Color::green());
        }
    }
}

TEST(Screen, clearSetsAllBlack) {
    cube::Screen s;
    s.fill(cube::Color::red());
    s.clear();
    for (int y = 0; y < cube::Screen::kSize; ++y) {
        for (int x = 0; x < cube::Screen::kSize; ++x) {
            EXPECT_EQ(s.getPixel(x, y), cube::Color::black());
        }
    }
}

TEST(Screen, fadeScalesAllPixels) {
    cube::Screen s;
    s.fill(cube::Color::white());
    s.fade(0.5F);
    EXPECT_EQ(s.getPixel(0, 0), cube::Color(127, 127, 127));
    s.fade(0.0F);
    EXPECT_EQ(s.getPixel(0, 0), cube::Color::black());
}

TEST(Screen, rowPointersAreNullForOutOfRangeY) {
    cube::Screen s;
    EXPECT_EQ(s.row(-1), nullptr);
    EXPECT_EQ(s.row(64), nullptr);
    EXPECT_NE(s.row(0), nullptr);
    EXPECT_NE(s.row(63), nullptr);
}

TEST(Screen, rowPointerReflectsContents) {
    cube::Screen s;
    s.setPixel(5, 7, cube::Color::blue());
    const cube::Color* row = s.row(7);
    ASSERT_NE(row, nullptr);
    EXPECT_EQ(row[5], cube::Color::blue());
    EXPECT_EQ(row[0], cube::Color::black());
}

TEST(Screen, vec2iAccessors) {
    cube::Screen s;
    s.setPixel(cube::Vec2i{3, 4}, cube::Color::white());
    EXPECT_EQ(s.getPixel(cube::Vec2i{3, 4}), cube::Color::white());
}

}  // namespace
