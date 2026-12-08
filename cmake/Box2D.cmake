# Fetches Box2D (the physics engine behind entity.physics, joints and forces)
# from its official repository. MIT licence. To upgrade, change LUMEN_BOX2D_TAG
# and re-run CMake configure; the bridge to it is src/core/PhysicsWorld.cpp.

include(FetchContent)

set(LUMEN_BOX2D_TAG "v3.1.1" CACHE STRING "Box2D git tag to build against")

set(BOX2D_SAMPLES    OFF CACHE BOOL "" FORCE)
set(BOX2D_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BOX2D_DOCS       OFF CACHE BOOL "" FORCE)
set(BOX2D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BOX2D_PROFILE    OFF CACHE BOOL "" FORCE)
set(BOX2D_VALIDATE   OFF CACHE BOOL "" FORCE)

FetchContent_Declare(box2d
    GIT_REPOSITORY https://github.com/erincatto/box2d.git
    GIT_TAG        ${LUMEN_BOX2D_TAG}
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(box2d)

