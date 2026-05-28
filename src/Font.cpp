#include <cube/Font.h>

#include <array>
#include <cctype>
#include <cstddef>
#include <span>
#include <string_view>

namespace cube {

namespace {

constexpr int kFontWidth = 4;
constexpr int kFontHeight = 6;

// clang-format off
constexpr std::array<Vec2i, 12> kG0 = { Vec2i{0,0},{1,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{1,4},{2,4} };
constexpr std::array<Vec2i,  5> kG1 = { Vec2i{1,0},{1,1},{1,2},{1,3},{1,4} };
constexpr std::array<Vec2i, 11> kG2 = { Vec2i{0,0},{1,0},{2,0},{2,1},{2,2},{1,2},{0,2},{0,3},{0,4},{1,4},{2,4} };
constexpr std::array<Vec2i, 10> kG3 = { Vec2i{0,0},{1,0},{2,0},{2,1},{2,2},{1,2},{2,3},{0,4},{1,4},{2,4} };
constexpr std::array<Vec2i,  9> kG4 = { Vec2i{0,0},{0,1},{0,2},{1,2},{2,0},{2,1},{2,2},{2,3},{2,4} };
constexpr std::array<Vec2i, 11> kG5 = { Vec2i{0,0},{1,0},{2,0},{0,1},{2,2},{1,2},{0,2},{2,3},{0,4},{1,4},{2,4} };
constexpr std::array<Vec2i, 12> kG6 = { Vec2i{0,0},{1,0},{2,0},{0,1},{1,2},{0,2},{2,2},{0,3},{2,3},{0,4},{1,4},{2,4} };
constexpr std::array<Vec2i,  7> kG7 = { Vec2i{0,0},{1,0},{2,0},{2,1},{2,2},{2,3},{2,4} };
constexpr std::array<Vec2i, 13> kG8 = { Vec2i{0,0},{1,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{1,4},{2,4},{1,2} };
constexpr std::array<Vec2i, 12> kG9 = { Vec2i{0,0},{1,0},{2,0},{0,1},{2,1},{0,2},{2,2},{2,3},{0,4},{1,4},{2,4},{1,2} };

constexpr std::array<Vec2i, 10> kGA = { Vec2i{1,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{2,4},{1,2} };
constexpr std::array<Vec2i, 11> kGB = { Vec2i{0,0},{1,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{1,4},{1,2} };
constexpr std::array<Vec2i,  7> kGC = { Vec2i{1,0},{2,0},{0,1},{0,2},{0,3},{1,4},{2,4} };
constexpr std::array<Vec2i, 10> kGD = { Vec2i{0,0},{1,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{1,4} };
constexpr std::array<Vec2i, 11> kGE = { Vec2i{0,0},{1,0},{2,0},{0,1},{0,2},{2,2},{0,3},{0,4},{1,4},{2,4},{1,2} };
constexpr std::array<Vec2i,  9> kGF = { Vec2i{0,0},{1,0},{2,0},{0,1},{0,2},{2,2},{0,3},{0,4},{1,2} };
constexpr std::array<Vec2i, 10> kGG = { Vec2i{1,0},{2,0},{0,1},{1,2},{0,2},{2,2},{0,3},{2,3},{1,4},{2,4} };
constexpr std::array<Vec2i, 11> kGH = { Vec2i{0,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{2,4},{1,2} };
constexpr std::array<Vec2i,  9> kGI = { Vec2i{0,0},{2,0},{1,0},{1,1},{1,2},{1,3},{1,4},{0,4},{2,4} };
constexpr std::array<Vec2i,  6> kGJ = { Vec2i{2,0},{2,1},{2,2},{2,3},{1,4},{0,4} };
constexpr std::array<Vec2i, 10> kGK = { Vec2i{0,0},{2,0},{0,1},{2,1},{0,2},{0,3},{2,3},{0,4},{2,4},{1,2} };
constexpr std::array<Vec2i,  7> kGL = { Vec2i{0,0},{0,1},{0,2},{0,3},{0,4},{1,4},{2,4} };
constexpr std::array<Vec2i, 12> kGM = { Vec2i{1,1},{0,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{2,4},{1,2} };
constexpr std::array<Vec2i, 13> kGN = { Vec2i{1,1},{1,3},{0,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{2,4},{1,2} };
constexpr std::array<Vec2i,  8> kGO = { Vec2i{1,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{1,4} };
constexpr std::array<Vec2i,  8> kGP = { Vec2i{0,0},{1,0},{0,1},{2,1},{0,2},{0,3},{0,4},{1,2} };
constexpr std::array<Vec2i, 10> kGQ = { Vec2i{1,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{1,4},{2,4},{1,3} };
constexpr std::array<Vec2i, 11> kGR = { Vec2i{0,0},{1,0},{0,1},{2,1},{0,2},{0,3},{0,4},{1,2},{1,3},{2,4},{2,2} };
constexpr std::array<Vec2i,  7> kGS = { Vec2i{1,0},{2,0},{0,1},{1,2},{2,3},{0,4},{1,4} };
constexpr std::array<Vec2i,  7> kGT = { Vec2i{0,0},{2,0},{1,0},{1,1},{1,2},{1,3},{1,4} };
constexpr std::array<Vec2i, 10> kGU = { Vec2i{0,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{1,4},{2,4} };
constexpr std::array<Vec2i,  8> kGV = { Vec2i{0,0},{2,0},{0,1},{2,1},{0,2},{2,2},{1,3},{1,4} };
constexpr std::array<Vec2i, 12> kGW = { Vec2i{0,0},{2,0},{0,1},{2,1},{0,2},{2,2},{0,3},{2,3},{0,4},{2,4},{1,2},{1,3} };
constexpr std::array<Vec2i, 10> kGX = { Vec2i{0,0},{2,0},{0,1},{2,1},{0,3},{2,3},{0,4},{2,4},{1,2},{1,3} };
constexpr std::array<Vec2i,  7> kGY = { Vec2i{0,0},{2,0},{0,1},{2,1},{1,2},{1,3},{1,4} };
constexpr std::array<Vec2i,  9> kGZ = { Vec2i{0,0},{1,0},{2,0},{0,4},{1,4},{2,4},{2,1},{1,2},{0,3} };

constexpr std::array<Vec2i,  2> kGColon  = { Vec2i{1,1},{1,3} };
constexpr std::array<Vec2i,  1> kGDot    = { Vec2i{1,4} };
constexpr std::array<Vec2i,  2> kGComma  = { Vec2i{1,3},{0,4} };
constexpr std::array<Vec2i, 12> kGMatrix = { Vec2i{0,0},{2,0},{1,1},{3,1},{0,2},{2,2},{1,3},{3,3},{0,4},{2,4},{1,5},{3,5} };
// clang-format on

[[nodiscard]] Bitmap1bpp toBitmap(std::span<const Vec2i> span) {
    return Bitmap1bpp{span.begin(), span.end()};
}

[[nodiscard]] std::span<const Vec2i> spanFor(char c) noexcept {
    switch (c) {
    case '0': return kG0;
    case '1': return kG1;
    case '2': return kG2;
    case '3': return kG3;
    case '4': return kG4;
    case '5': return kG5;
    case '6': return kG6;
    case '7': return kG7;
    case '8': return kG8;
    case '9': return kG9;
    case 'A': return kGA;
    case 'B': return kGB;
    case 'C': return kGC;
    case 'D': return kGD;
    case 'E': return kGE;
    case 'F': return kGF;
    case 'G': return kGG;
    case 'H': return kGH;
    case 'I': return kGI;
    case 'J': return kGJ;
    case 'K': return kGK;
    case 'L': return kGL;
    case 'M': return kGM;
    case 'N': return kGN;
    case 'O': return kGO;
    case 'P': return kGP;
    case 'Q': return kGQ;
    case 'R': return kGR;
    case 'S': return kGS;
    case 'T': return kGT;
    case 'U': return kGU;
    case 'V': return kGV;
    case 'W': return kGW;
    case 'X': return kGX;
    case 'Y': return kGY;
    case 'Z': return kGZ;
    case ':': return kGColon;
    case '.': return kGDot;
    case ',': return kGComma;
    default:  return kGMatrix;
    }
}

}  // namespace

int Font::fontWidth() noexcept { return kFontWidth; }
int Font::fontHeight() noexcept { return kFontHeight; }

int Font::getStringWidth(std::string_view s) noexcept {
    return static_cast<int>(s.size()) * kFontWidth;
}

Bitmap1bpp Font::getBitmapFromChar(char c) {
    if (c == ' ') {
        return {};
    }
    const auto k = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return toBitmap(spanFor(k));
}

}  // namespace cube
