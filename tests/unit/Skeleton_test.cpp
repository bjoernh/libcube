#include <cube/cube.h>

#include <gtest/gtest.h>

TEST(Skeleton, libraryVersionMatchesPackage) {
    const auto v = cube::libraryVersion();
    EXPECT_EQ(v.major, 3U);
    EXPECT_EQ(v.minor, 0U);
    EXPECT_EQ(v.patch, 0U);
}
