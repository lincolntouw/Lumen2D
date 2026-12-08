# Lumen2DPlayer: the runtime that exported games ship with.
# It is built into bin/<Config>/runtime/ together with its Qt DLLs, and the
# editor's "Build" command copies that whole folder into the game's build.

add_executable(Lumen2DPlayer WIN32
    main.cpp
    PlayerWindow.h  PlayerWindow.cpp
    DebugTools.h    DebugTools.cpp
)
target_link_libraries(Lumen2DPlayer PRIVATE lumen_core)

set_target_properties(Lumen2DPlayer PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${LUMEN_BIN_DIR}/runtime")

lumen_deploy_qt(Lumen2DPlayer)
lumen_deploy_msvc_runtime(Lumen2DPlayer)
