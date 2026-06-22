#include <cube/cube.h>

#include <gtest/gtest.h>

TEST(Skeleton, libraryVersionMatchesPackage) {
    const auto v = cube::libraryVersion();
    EXPECT_EQ(v.major, 2U);
    EXPECT_EQ(v.minor, 2U);
    EXPECT_EQ(v.patch, 2U);
}
