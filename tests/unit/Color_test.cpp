#include <cube/Color.h>

#include <gtest/gtest.h>

#include <sstream>

namespace {

TEST(Color, defaultConstructIsBlack) {
    const cube::Color c{};
    EXPECT_EQ(c.r(), 0U);
    EXPECT_EQ(c.g(), 0U);
    EXPECT_EQ(c.b(), 0U);
    EXPECT_EQ(c, cube::Color::black());
}

TEST(Color, brightnessConstructorFillsAllChannels) {
    const cube::Color c{120};
    EXPECT_EQ(c.r(), 120U);
    EXPECT_EQ(c.g(), 120U);
    EXPECT_EQ(c.b(), 120U);
}

TEST(Color, factoryStatics) {
    EXPECT_EQ(cube::Color::white(), cube::Color(255, 255, 255));
    EXPECT_EQ(cube::Color::red(),   cube::Color(255, 0, 0));
    EXPECT_EQ(cube::Color::green(), cube::Color(0, 255, 0));
    EXPECT_EQ(cube::Color::blue(),  cube::Color(0, 0, 255));
    EXPECT_EQ(cube::Color::black(), cube::Color(0, 0, 0));
}

TEST(Color, additionSaturates) {
    const cube::Color a{200, 50, 0};
    const cube::Color b{100, 100, 0};
    const cube::Color s = a + b;
    EXPECT_EQ(s, cube::Color(255, 150, 0));
}

TEST(Color, subtractionClampsToZero) {
    const cube::Color a{10, 200, 50};
    const cube::Color b{50, 100, 50};
    const cube::Color s = a - b;
    EXPECT_EQ(s, cube::Color(0, 100, 0));
}

TEST(Color, scalarMultiplyClamps) {
    const cube::Color c{100, 200, 50};
    EXPECT_EQ(c * 0.5F, cube::Color(50, 100, 25));
    EXPECT_EQ(c * 0.0F, cube::Color::black());
    EXPECT_EQ(cube::Color(200, 200, 200) * 2.0F, cube::Color::white());
    EXPECT_EQ(c * -1.0F, cube::Color::black());
}

TEST(Color, equality) {
    EXPECT_TRUE(cube::Color(1, 2, 3) == cube::Color(1, 2, 3));
    EXPECT_TRUE(cube::Color(1, 2, 3) != cube::Color(1, 2, 4));
}

TEST(Color, fromHSV_primaryHues) {
    EXPECT_EQ(cube::Color::fromHSV(0.0F,   1.0F, 1.0F), cube::Color::red());
    EXPECT_EQ(cube::Color::fromHSV(120.0F, 1.0F, 1.0F), cube::Color::green());
    EXPECT_EQ(cube::Color::fromHSV(240.0F, 1.0F, 1.0F), cube::Color::blue());
}

TEST(Color, fromHSV_zeroSaturationIsGrey) {
    const cube::Color c = cube::Color::fromHSV(180.0F, 0.0F, 0.5F);
    EXPECT_EQ(c.r(), c.g());
    EXPECT_EQ(c.g(), c.b());
    EXPECT_NEAR(c.r(), 127U, 1U);
}

TEST(Color, fromHSV_hueWrap) {
    EXPECT_EQ(cube::Color::fromHSV(360.0F, 1.0F, 1.0F), cube::Color::red());
    EXPECT_EQ(cube::Color::fromHSV(-360.0F, 1.0F, 1.0F), cube::Color::red());
    EXPECT_EQ(cube::Color::fromHSV(720.0F + 120.0F, 1.0F, 1.0F), cube::Color::green());
}

TEST(Color, ostreamFormat) {
    std::ostringstream os;
    os << cube::Color(1, 2, 3);
    EXPECT_EQ(os.str(), "RGB(1,2,3)");
}

TEST(Color, randomGivesByteInRange) {
    for (int i = 0; i < 64; ++i) {
        const auto c = cube::Color::random();
        EXPECT_LE(c.r(), 255U);
        EXPECT_LE(c.g(), 255U);
        EXPECT_LE(c.b(), 255U);
    }
}

TEST(Color, randomRedOnlyRedIsNonZero) {
    bool anyNonZero = false;
    for (int i = 0; i < 64; ++i) {
        const auto c = cube::Color::randomRed();
        EXPECT_EQ(c.g(), 0U);
        EXPECT_EQ(c.b(), 0U);
        if (c.r() != 0U) {
            anyNonZero = true;
        }
    }
    EXPECT_TRUE(anyNonZero);
}

}  // namespace
