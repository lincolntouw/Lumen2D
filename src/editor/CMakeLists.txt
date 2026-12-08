# Lumen2DStudio: the editor application.

add_executable(Lumen2DStudio WIN32
    main.cpp
    MainWindow.h            MainWindow.cpp
    Icons.h                 Icons.cpp
    EditorSettings.h        EditorSettings.cpp
    SettingsDialog.h        SettingsDialog.cpp
    RecentProjects.h        RecentProjects.cpp
    LandingPage.h           LandingPage.cpp
    NewProjectDialog.h      NewProjectDialog.cpp
    ExplorerPanel.h         ExplorerPanel.cpp
    PropertiesPanel.h       PropertiesPanel.cpp
    PropertyProviders.h     PropertyProviders.cpp
    EditorDocument.h
    CenterTabs.h            CenterTabs.cpp
    TabSwitcher.h           TabSwitcher.cpp
    scene/SceneView.h         scene/SceneView.cpp
    scene/SceneDocument.h     scene/SceneDocument.cpp
    ViewportPanel.h         ViewportPanel.cpp
    script/CodeEditor.h       script/CodeEditor.cpp
    script/LuauHighlighter.h  script/LuauHighlighter.cpp
    script/FindBar.h          script/FindBar.cpp
    script/ScriptDocument.h   script/ScriptDocument.cpp
    script/ApiDatabase.h      script/ApiDatabase.cpp
    script/ScriptAnalyzer.h   script/ScriptAnalyzer.cpp
    script/TypeChecker.h      script/TypeChecker.cpp
    build/GameBuilder.h       build/GameBuilder.cpp
    build/BuildDialog.h       build/BuildDialog.cpp
    resources/editor.qrc
)

target_include_directories(Lumen2DStudio PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# Luau.Analysis: the real type checker behind script/TypeChecker.
target_link_libraries(Lumen2DStudio PRIVATE lumen_core Qt6::Svg Luau.Analysis)
target_compile_definitions(Lumen2DStudio PRIVATE LUMEN_DOCS_DIR="${CMAKE_SOURCE_DIR}/docs")

# The editor exports games by copying the player runtime, so build it first.
add_dependencies(Lumen2DStudio Lumen2DPlayer)

lumen_deploy_qt(Lumen2DStudio)
lumen_deploy_msvc_runtime(Lumen2DStudio)
