#include <cube/Font.h>

#include <gtest/gtest.h>

namespace {

TEST(Font, dimensions) {
    EXPECT_EQ(cube::Font::fontWidth(), 4);
    EXPECT_EQ(cube::Font::fontHeight(), 6);
}

TEST(Font, layoutSentinels) {
    EXPECT_EQ(cube::Font::centered, -1);
    EXPECT_EQ(cube::Font::right, -2);
}

TEST(Font, stringWidthScalesByLength) {
    EXPECT_EQ(cube::Font::getStringWidth(""),     0);
    EXPECT_EQ(cube::Font::getStringWidth("A"),    4);
    EXPECT_EQ(cube::Font::getStringWidth("ABCD"), 16);
}

TEST(Font, spaceIsEmptyBitmap) {
    EXPECT_TRUE(cube::Font::getBitmapFromChar(' ').empty());
}

TEST(Font, digitsAndLettersAreNonEmpty) {
    for (const char c : std::string_view{"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"}) {
        EXPECT_FALSE(cube::Font::getBitmapFromChar(c).empty()) << "missing glyph: " << c;
    }
}

TEST(Font, lowercaseFallsBackToUppercase) {
    EXPECT_EQ(cube::Font::getBitmapFromChar('a'), cube::Font::getBitmapFromChar('A'));
    EXPECT_EQ(cube::Font::getBitmapFromChar('z'), cube::Font::getBitmapFromChar('Z'));
}

TEST(Font, punctuation) {
    EXPECT_FALSE(cube::Font::getBitmapFromChar(':').empty());
    EXPECT_FALSE(cube::Font::getBitmapFromChar('.').empty());
    EXPECT_FALSE(cube::Font::getBitmapFromChar(',').empty());
}

TEST(Font, unknownCharFallsBackToMatrixGlyph) {
    // Legacy behaviour: unknown chars render the "matrix" placeholder.
    EXPECT_FALSE(cube::Font::getBitmapFromChar('?').empty());
}

TEST(Font, digit0GlyphLegacyShape) {
    // Legacy `char_0` has these 12 on-pixels (Font6px.h lines 17-30).
    const cube::Bitmap1bpp expected{
        {0,0}, {1,0}, {2,0}, {0,1}, {2,1}, {0,2},
        {2,2}, {0,3}, {2,3}, {0,4}, {1,4}, {2,4},
    };
    EXPECT_EQ(cube::Font::getBitmapFromChar('0'), expected);
}

}  // namespace
