find_package(GTest REQUIRED)
include(GoogleTest)

set(LIBCUBE_TEST_SOURCES
    unit/Skeleton_test.cpp
    unit/Color_test.cpp
    unit/Geometry_test.cpp
    unit/Font_test.cpp
    unit/Screen_test.cpp
    unit/CubeApp_test.cpp
    unit/CubeAppGeometry_test.cpp
    unit/Pack_test.cpp
    unit/Codec_test.cpp
    unit/RunBackendSelection_test.cpp
)

if(UNIX AND NOT APPLE)
    list(APPEND LIBCUBE_TEST_SOURCES
        unit/BufferPool_test.cpp
        integration/LocalBackend_test.cpp
    )
endif()

add_executable(cube_unit_tests ${LIBCUBE_TEST_SOURCES})
target_link_libraries(cube_unit_tests
    PRIVATE
        cube::cube
        cube_warnings
        cube_third_party
        GTest::gtest
        GTest::gtest_main
)
target_include_directories(cube_unit_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(cube_unit_tests)
