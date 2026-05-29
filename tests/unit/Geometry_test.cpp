#include <cube/Geometry.h>

#include <gtest/gtest.h>

namespace {

TEST(Geometry, virtualCubeConstants) {
    EXPECT_EQ(cube::CUBE_SIZE, 64);
    EXPECT_EQ(cube::CUBE_MAX_INDEX, 63);
    EXPECT_EQ(cube::CUBE_CENTER, 32);
    EXPECT_EQ(cube::VIRTUAL_CUBE_SIZE, 66);
    EXPECT_EQ(cube::VIRTUAL_CUBE_MIN_INDEX, 0);
    EXPECT_EQ(cube::VIRTUAL_CUBE_MAX_INDEX, 65);
    EXPECT_EQ(cube::VIRTUAL_CUBE_CENTER, 33);
    EXPECT_EQ(cube::VIRTUAL_SURFACE_LOW, 0);
    EXPECT_EQ(cube::VIRTUAL_SURFACE_HIGH, 65);
    EXPECT_EQ(cube::VIRTUAL_INTERIOR_MIN, 1);
    EXPECT_EQ(cube::VIRTUAL_INTERIOR_MAX, 64);
    EXPECT_EQ(cube::FACE_COUNT, 6);
}

TEST(Geometry, vec3CompoundAssignment) {
    cube::Vec3i a{1, 2, 3};
    a += cube::Vec3i{10, 20, 30};
    EXPECT_EQ(a, (cube::Vec3i{11, 22, 33}));
    a -= cube::Vec3i{1, 2, 3};
    EXPECT_EQ(a, (cube::Vec3i{10, 20, 30}));

    cube::Vec3f f{1.0F, 0.0F, -1.0F};
    f += cube::Vec3f{0.5F, 0.5F, 0.5F};
    EXPECT_FLOAT_EQ(f.x, 1.5F);
    EXPECT_FLOAT_EQ(f.y, 0.5F);
    EXPECT_FLOAT_EQ(f.z, -0.5F);
}

TEST(Geometry, vec2CompoundAssignment) {
    cube::Vec2i a{3, 4};
    a += cube::Vec2i{1, 1};
    EXPECT_EQ(a, (cube::Vec2i{4, 5}));
    a -= cube::Vec2i{4, 5};
    EXPECT_EQ(a, (cube::Vec2i{0, 0}));
}

TEST(Geometry, faceEnumIndices) {
    EXPECT_EQ(cube::faceIndex(cube::ScreenNumber::front),  0);
    EXPECT_EQ(cube::faceIndex(cube::ScreenNumber::right),  1);
    EXPECT_EQ(cube::faceIndex(cube::ScreenNumber::back),   2);
    EXPECT_EQ(cube::faceIndex(cube::ScreenNumber::left),   3);
    EXPECT_EQ(cube::faceIndex(cube::ScreenNumber::top),    4);
    EXPECT_EQ(cube::faceIndex(cube::ScreenNumber::bottom), 5);
}

TEST(Geometry, vec3IntArithmetic) {
    constexpr cube::Vec3i a{1, 2, 3};
    constexpr cube::Vec3i b{10, 20, 30};
    constexpr cube::Vec3i sum = a + b;
    constexpr cube::Vec3i diff = b - a;
    EXPECT_EQ(sum,  cube::Vec3i(11, 22, 33));
    EXPECT_EQ(diff, cube::Vec3i(9, 18, 27));
    EXPECT_EQ(a * 2, cube::Vec3i(2, 4, 6));
}

TEST(Geometry, vec2IntArithmetic) {
    constexpr cube::Vec2i a{2, 3};
    constexpr cube::Vec2i b{5, 7};
    EXPECT_EQ(a + b, cube::Vec2i(7, 10));
    EXPECT_EQ(b - a, cube::Vec2i(3, 4));
    EXPECT_EQ(a * 3, cube::Vec2i(6, 9));
}

TEST(Geometry, vec3Indexing) {
    cube::Vec3i v{4, 5, 6};
    EXPECT_EQ(v[0], 4);
    EXPECT_EQ(v[1], 5);
    EXPECT_EQ(v[2], 6);
    v[1] = 99;
    EXPECT_EQ(v.y, 99);
}

TEST(Geometry, vec3Equality) {
    EXPECT_TRUE(cube::Vec3i(1, 2, 3) == cube::Vec3i(1, 2, 3));
    EXPECT_TRUE(cube::Vec3i(1, 2, 3) != cube::Vec3i(1, 2, 4));
}

TEST(Geometry, vec3FloatArithmetic) {
    const cube::Vec3f a{1.5F, 2.5F, 3.5F};
    const cube::Vec3f b = a * 2.0F;
    EXPECT_FLOAT_EQ(b.x, 3.0F);
    EXPECT_FLOAT_EQ(b.y, 5.0F);
    EXPECT_FLOAT_EQ(b.z, 7.0F);
}

}  // namespace
