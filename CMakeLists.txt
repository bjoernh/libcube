cmake_minimum_required(VERSION 3.20)

project(libcube
    VERSION 3.0.0
    DESCRIPTION "Cube 2.0 application library"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "" FORCE)
endif()

option(LIBCUBE_BUILD_TESTS    "Build unit tests"          ON)
option(LIBCUBE_BUILD_EXAMPLES "Build example apps"        ON)
option(LIBCUBE_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)
option(LIBCUBE_CLANG_TIDY "Run clang-tidy during compilation" OFF)

if(LIBCUBE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES clang-tidy)
    if(CLANG_TIDY_EXE)
        set(CMAKE_CXX_CLANG_TIDY ${CLANG_TIDY_EXE})
    else()
        message(FATAL_ERROR "clang-tidy requested but not found")
    endif()
endif()

# Vendored header-only deps, exposed as SYSTEM includes so their own code does
# not trip our -Werror warning set.
add_library(cube_third_party INTERFACE)
target_include_directories(cube_third_party SYSTEM INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

add_library(cube_warnings INTERFACE)
target_compile_options(cube_warnings INTERFACE
    -Wall -Wextra -Wpedantic
    -Wshadow -Wnon-virtual-dtor -Wcast-align -Wunused
    -Woverloaded-virtual -Wconversion -Wsign-conversion
    -Wnull-dereference -Wdouble-promotion -Wformat=2
)
if(LIBCUBE_WARNINGS_AS_ERRORS)
    target_compile_options(cube_warnings INTERFACE -Werror)
endif()

# ── Library ──────────────────────────────────────────────────────────────────
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
# Legacy fixed-function OpenGL drives the SDL cube simulator (no GL loader).
find_package(OpenGL REQUIRED)

add_library(cube SHARED
    src/Version.cpp
    src/Color.cpp
    src/Font.cpp
    src/Screen.cpp
    src/Surface2D.cpp
    src/CubeApp.cpp
    src/GameStartMenu.cpp
    src/Params.cpp
    src/ParamStore.cpp
    src/Run.cpp
    src/sensors/StubSensors.cpp
    src/sensors/InputState.cpp
    src/sensors/Joystick.cpp
    src/sensors/AudioAnalysis.cpp
    src/sensors/Microphone.cpp
    src/sensors/ImuMath.cpp
    src/frontend/Frontend.cpp
    src/frontend/Pack.cpp
    src/backend/SdlBackend.cpp
    src/backend/StripPresenter.cpp
    src/backend/CubeSimPresenter.cpp
    src/backend/cube_sim/CubeCamera.cpp
    src/backend/cube_sim/SdlMode.cpp
    src/backend/cube_sim/CubeGeometry.cpp
    src/backend/cube_sim/LedGrid.cpp
    src/control/Codec.cpp
    src/schema/SchemaLoader.cpp
)
target_include_directories(cube PRIVATE src)
target_link_libraries(cube PRIVATE PkgConfig::SDL2 OpenGL::GL cube_third_party)
# macOS ships a deprecated legacy-GL API; silence it so it doesn't trip -Werror.
if(APPLE)
    target_compile_definitions(cube PRIVATE GL_SILENCE_DEPRECATION)
endif()

# Sources required by the remote backend — compile on all Unix platforms
# (macOS for dev, Linux for production).
if(UNIX)
    target_sources(cube PRIVATE
        src/control/ControlPlaneClient.cpp
        src/control/Journal.cpp
        src/control/StreamConn.cpp
        src/backend/RemoteBackend.cpp
        src/backend/FrameSocket.cpp
        src/proto/SessionToken.cpp
    )
    find_package(Threads REQUIRED)
    target_link_libraries(cube PRIVATE Threads::Threads)
endif()

# Sources that are Linux-only (memfd / SCM_RIGHTS / IIO / SEQPACKET ctl socket).
if(UNIX AND NOT APPLE)
    target_sources(cube PRIVATE
        src/control/SeqpacketConn.cpp
        src/control/BufferPool.cpp
        src/control/OverlayRegistry.cpp
        src/control/OverlayHandle.cpp
        src/backend/LocalBackend.cpp
        src/sensors/Imu.cpp
    )
    pkg_check_modules(SYSTEMD IMPORTED_TARGET libsystemd)
    if(SYSTEMD_FOUND)
        target_compile_definitions(cube PRIVATE LIBCUBE_HAVE_SYSTEMD)
        target_link_libraries(cube PRIVATE PkgConfig::SYSTEMD)
    endif()
endif()
add_library(cube::cube ALIAS cube)

set_target_properties(cube PROPERTIES
    # SOVERSION stays 2: the 3.0.0 release is additive (new overlay/transition
    # symbols, nothing removed or changed) so the ABI is backward-compatible and
    # the runtime package remains libcube2. Marketing version ≠ soname.
    SOVERSION 2
    VERSION   3.0.0
    POSITION_INDEPENDENT_CODE ON
)

target_include_directories(cube
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(cube PRIVATE cube_warnings)

# ── pkg-config ───────────────────────────────────────────────────────────────
# GNUInstallDirs must be included BEFORE configuring cube.pc: cube.pc.in
# substitutes @CMAKE_INSTALL_INCLUDEDIR@ / @CMAKE_INSTALL_LIBDIR@, which are only
# defined by GNUInstallDirs. Configuring first left them empty, so the generated
# cube.pc carried `-I${prefix}` / `-L${prefix}` instead of `${prefix}/include` /
# `${prefix}/lib`. That is harmless for a /usr (or /usr/local) install — those
# are default search paths — but breaks consumers of a non-system prefix
# (e.g. a from-source -DCMAKE_INSTALL_PREFIX=/opt/libcube fails with
# `cube/cube.h: No such file or directory`).
include(GNUInstallDirs)
configure_file(cube.pc.in ${CMAKE_CURRENT_BINARY_DIR}/cube.pc @ONLY)

# ── Install ──────────────────────────────────────────────────────────────────
install(TARGETS cube
    LIBRARY  DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE  DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME  DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY include/cube
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cube.pc
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
)

# ── Tests ────────────────────────────────────────────────────────────────────
if(LIBCUBE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(LIBCUBE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
