# lumen_core: code shared by the editor AND the exported game player.
# Anything that must behave identically in both (the world, the Luau runtime,
# rendering) belongs here. Editor-only UI goes in src/editor.

add_library(lumen_core STATIC
    LogBus.h            LogBus.cpp
    Project.h           Project.cpp
    BuildInfo.h         BuildInfo.cpp
    GameWorld.h         GameWorld.cpp
    Particles.h         Particles.cpp
    EntityProperties.h  EntityProperties.cpp
    InputState.h
    GameSession.h       GameSession.cpp
    LuauRuntime.h       LuauRuntime.cpp
    Scene.h             Scene.cpp
    api/ApiCommon.h     api/ApiCommon.cpp
    api/Globals.cpp
    api/Entity.cpp
    api/Color.cpp
    api/Random.cpp
    api/World.cpp
    api/Input.cpp
    api/Game.cpp
    api/Camera.cpp
    api/Task.cpp
    api/Enum.cpp
    api/Window.cpp
    Physics.h           Physics.cpp
    PhysicsWorld.h      PhysicsWorld.cpp
    api/Joint.cpp
    api/Widget.cpp
    api/Signal.cpp
    api/Sound.cpp
    api/Fs.cpp
    Audio.h             Audio.cpp
    GameView.h          GameView.cpp
    EntityPainter.h     EntityPainter.cpp
    Theme.h             Theme.cpp
    Icons.h             Icons.cpp
    EntityClass.h       EntityClass.cpp
    EntityPropertyRows.h EntityPropertyRows.cpp
    widgets/OutputView.h    widgets/OutputView.cpp
    widgets/PropertyRows.h
    widgets/PropertiesPanel.h widgets/PropertiesPanel.cpp
    widgets/LiveExplorer.h  widgets/LiveExplorer.cpp
    widgets/CommandBar.h    widgets/CommandBar.cpp
    resources/core.qrc
)

# Lets other targets write #include "core/GameWorld.h".
target_include_directories(lumen_core PUBLIC "${CMAKE_SOURCE_DIR}/src")

target_compile_definitions(lumen_core PUBLIC
    LUMEN_VERSION="${PROJECT_VERSION}")

target_link_libraries(lumen_core
    PUBLIC  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::Multimedia
    PRIVATE Luau.VM Luau.Compiler box2d)
