# Fetches the Luau language (VM + compiler; the editor also uses Analysis) from its official repository.
# To upgrade Luau, change LUMEN_LUAU_TAG and re-run CMake configure.

include(FetchContent)

set(LUMEN_LUAU_TAG "0.749" CACHE STRING "Luau git tag to build against")

set(LUAU_BUILD_CLI   OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_WEB   OFF CACHE BOOL "" FORCE)
# Luau's own CMakeLists may declare an old minimum version; CMake 4 needs this.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

FetchContent_Declare(luau
    GIT_REPOSITORY https://github.com/luau-lang/luau.git
    GIT_TAG        ${LUMEN_LUAU_TAG}
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL   # only build the Luau targets we actually link (VM + Compiler, Analysis)
)
FetchContent_MakeAvailable(luau)
