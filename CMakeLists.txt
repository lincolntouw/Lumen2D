# Lumen2D - a small 2D game engine + editor built on Qt 6 Widgets and Luau.
# See docs/BUILDING.md for how to configure and build.

cmake_minimum_required(VERSION 3.28)
project(Lumen2D VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Compile the files of each target in parallel (MSBuild only builds targets in parallel otherwise).
if(MSVC)
    add_compile_options(/MP)
endif()

# Everything lands in build/bin/<Config>/ so the editor can find the player
# runtime next to itself (bin/<Config>/runtime/). See docs/ARCHITECTURE.md.
set(LUMEN_BIN_DIR "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${LUMEN_BIN_DIR}")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Svg Multimedia)

include(cmake/Luau.cmake)
include(cmake/Box2D.cmake)
include(cmake/Deploy.cmake)

add_subdirectory(src/core)
add_subdirectory(src/player)
add_subdirectory(src/editor)

# Automated tests (QtTest + CTest): cmake --build build --config Debug, then
#   ctest --test-dir build -C Debug --output-on-failure   (or tools\test.bat)
option(LUMEN_BUILD_TESTS "Build the tests in tests/" ON)
if(LUMEN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
