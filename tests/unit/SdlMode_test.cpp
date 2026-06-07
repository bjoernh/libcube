// Pure env-driven selection for the SDL fallback: CUBE_SDL_MODE + CUBE_SIM_SIZE.

#include "backend/cube_sim/SdlMode.h"

#include <gtest/gtest.h>

namespace {

using cube::detail::chooseSdlMode;
using cube::detail::readSimSize;
using cube::detail::SdlMode;

TEST(SdlMode, defaultsToCubeWhenUnsetAndGlAvailable) {
    EXPECT_EQ(chooseSdlMode(nullptr, true), SdlMode::Cube);
    EXPECT_EQ(chooseSdlMode("", true), SdlMode::Cube);
}

TEST(SdlMode, explicitTokensSelectMode) {
    EXPECT_EQ(chooseSdlMode("cube", true), SdlMode::Cube);
    EXPECT_EQ(chooseSdlMode("strip", true), SdlMode::Strip);
}

TEST(SdlMode, unknownTokenFallsBackToCube) {
    EXPECT_EQ(chooseSdlMode("bogus", true), SdlMode::Cube);
}

TEST(SdlMode, cubeDowngradesToStripWhenGlUnavailable) {
    EXPECT_EQ(chooseSdlMode(nullptr, false), SdlMode::Strip);
    EXPECT_EQ(chooseSdlMode("cube", false), SdlMode::Strip);
    EXPECT_EQ(chooseSdlMode("bogus", false), SdlMode::Strip);
}

TEST(SdlMode, explicitStripStaysStripRegardlessOfGl) {
    EXPECT_EQ(chooseSdlMode("strip", true), SdlMode::Strip);
    EXPECT_EQ(chooseSdlMode("strip", false), SdlMode::Strip);
}

TEST(SdlMode, readSimSizeDefaultsWhenUnsetOrGarbage) {
    EXPECT_EQ(readSimSize(nullptr), cube::detail::kDefaultSimSize);
    EXPECT_EQ(readSimSize(""), cube::detail::kDefaultSimSize);
    EXPECT_EQ(readSimSize("abc"), cube::detail::kDefaultSimSize);
    EXPECT_EQ(readSimSize("100abc"), cube::detail::kDefaultSimSize);  // trailing garbage
}

TEST(SdlMode, readSimSizeParsesAndClamps) {
    EXPECT_EQ(readSimSize("1000"), 1000);
    EXPECT_EQ(readSimSize("64"), cube::detail::kMinSimSize);       // below min → clamp up
    EXPECT_EQ(readSimSize("999999"), cube::detail::kMaxSimSize);   // above max → clamp down
    EXPECT_EQ(readSimSize("0"), cube::detail::kDefaultSimSize);    // non-positive → default
}

}  // namespace
