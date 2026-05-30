add_executable(hello_strip hello_strip/main.cpp)
target_link_libraries(hello_strip PRIVATE cube::cube cube_warnings)

add_executable(cube_test cube_test/main.cpp)
target_link_libraries(cube_test PRIVATE cube::cube cube_warnings)
