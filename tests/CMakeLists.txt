# Lumen2D tests: one QtTest program per area, run by CTest.
#   tools\test.bat                 build Debug and run them all
#   ctest --test-dir build -C Debug --output-on-failure -R physics   just one
#
# Tests run with the offscreen platform (no windows pop up; QT_FORCE_STDERR_LOGGING
# makes QtTest print to the console instead of the debugger) and step games in
# fixed 1/60 s frames, so results don't depend on how fast the PC is.

find_package(Qt6 REQUIRED COMPONENTS Test)

get_filename_component(LUMEN_QT_ROOT "${Qt6_DIR}/../../.." ABSOLUTE)

function(lumen_add_test name)
    cmake_parse_arguments(T "" "" "LIBS" ${ARGN})
    add_executable(${name} ${name}.cpp TestUtil.h)
    target_link_libraries(${name} PRIVATE ${T_LIBS} Qt6::Test)
    target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}")
    # Keep test programs out of bin/<Config> (that folder is what gets deployed).
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests/$<CONFIG>")
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1;QT_PLUGIN_PATH=${LUMEN_QT_ROOT}/plugins;LUMEN_RUNTIME_DIR=$<TARGET_FILE_DIR:Lumen2DPlayer>"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${LUMEN_QT_ROOT}/bin")
endfunction()

lumen_add_test(test_script  LIBS lumen_core)     # Luau API: Enum, entities, hierarchy, command bar
lumen_add_test(test_physics LIBS lumen_core)     # landing on edges, running over tile seams, ...
lumen_add_test(test_scene   LIBS lumen_core)     # .scene / project.lumen save + load round trips
lumen_add_test(test_editor  LIBS lumen_editor)   # script editor keys, image tab, templates, API docs
lumen_add_test(test_build   LIBS lumen_editor)   # exporting a game, with an icon

# The build test copies the player runtime.
add_dependencies(test_build Lumen2DPlayer)
