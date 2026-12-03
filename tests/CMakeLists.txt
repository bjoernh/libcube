find_package(GTest REQUIRED)
include(GoogleTest)

set(LIBCUBE_TEST_SOURCES
    unit/Skeleton_test.cpp
    unit/Color_test.cpp
    unit/Geometry_test.cpp
    unit/Font_test.cpp
    unit/Screen_test.cpp
    unit/Surface2D_test.cpp
    unit/CubeApp_test.cpp
    unit/CubeAppGeometry_test.cpp
    unit/GameStartMenu_test.cpp
    unit/Pack_test.cpp
    unit/Proto_test.cpp
    unit/Codec_test.cpp
    unit/RunBackendSelection_test.cpp
    unit/InputState_test.cpp
    unit/AudioAnalysis_test.cpp
    unit/ImuMath_test.cpp
    unit/CubeCamera_test.cpp
    unit/SdlMode_test.cpp
    unit/CubeGeometry_test.cpp
    unit/LedGrid_test.cpp
    unit/SchemaLoader_test.cpp
    unit/Overlay_test.cpp
    integration/SdlParams_test.cpp
)

if(UNIX AND NOT APPLE)
    list(APPEND LIBCUBE_TEST_SOURCES
        unit/BufferPool_test.cpp
        unit/SessionToken_test.cpp
        integration/LocalBackend_test.cpp
        integration/CubedProtocol_test.cpp
        integration/FrameSocket_test.cpp
        integration/RemoteBackend_test.cpp
        integration/ClientOverlay_test.cpp
        integration/OverlayClient_test.cpp
        integration/RealCubedOverlay_test.cpp
        integration/ImuIio_test.cpp
    )
endif()

add_executable(cube_unit_tests ${LIBCUBE_TEST_SOURCES})

# CubedProtocol_test spawns the real cubed daemon when present. Bake in the
# sibling-repo debug-build path; $CUBE_CUBED_BIN overrides at runtime, and the
# test self-skips when the binary is absent.
set_source_files_properties(integration/CubedProtocol_test.cpp PROPERTIES
    COMPILE_DEFINITIONS
        "CUBED_DEFAULT_BIN=\"${CMAKE_SOURCE_DIR}/../cube/target/debug/cubed\"")

# RealCubedOverlay_test (W3.5) spawns the real cubed binary to prove the overlay
# + transition protocol round-trips. In the meta-repo the core daemon is the
# sibling `../core`; $CUBE_CUBED_BIN overrides at runtime for other layouts.
set_source_files_properties(integration/RealCubedOverlay_test.cpp PROPERTIES
    COMPILE_DEFINITIONS
        "CUBED_DEFAULT_BIN=\"${CMAKE_SOURCE_DIR}/../core/target/debug/cubed\"")

# Codec_test consumes cube-proto's golden wire fixtures (R4.3/R7.1) when the
# sibling cube-proto repo is present; the fixture assertions self-skip otherwise. Only
# bake the definition when the directory actually exists so a standalone libcube
# checkout still compiles cleanly.
set(LIBCUBE_WIRE_FIXTURES_DIR "${CMAKE_SOURCE_DIR}/../cube-proto/crates/cube-proto/tests/fixtures/wire")
if(EXISTS "${LIBCUBE_WIRE_FIXTURES_DIR}")
    set_source_files_properties(unit/Codec_test.cpp PROPERTIES
        COMPILE_DEFINITIONS "CUBE_WIRE_FIXTURES_DIR=\"${LIBCUBE_WIRE_FIXTURES_DIR}\"")
endif()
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
