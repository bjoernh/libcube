add_executable(hello_strip hello_strip/main.cpp)
target_link_libraries(hello_strip PRIVATE cube::cube cube_warnings)
