# lumen_deploy_qt(<target>)
# After <target> is built, copy the Qt DLLs/plugins it needs next to its .exe
# using windeployqt, so it runs without Qt on PATH. This is also what makes the
# player "runtime" folder self-contained, so exported games run anywhere.

find_program(LUMEN_WINDEPLOYQT windeployqt
    HINTS "${Qt6_DIR}/../../../bin" "${QT6_INSTALL_PREFIX}/bin"
    REQUIRED)

function(lumen_deploy_qt target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${LUMEN_WINDEPLOYQT}"
                $<IF:$<CONFIG:Debug>,--debug,--release>
                --no-translations --no-system-d3d-compiler --no-opengl-sw
                --no-compiler-runtime --verbose 0
                "$<TARGET_FILE:${target}>"
        COMMENT "Deploying Qt libraries for ${target}"
        VERBATIM)
endfunction()

# lumen_deploy_msvc_runtime(<target>)
# Copies the Visual C++ runtime DLLs (vcruntime140.dll, msvcp140.dll, ...) next
# to <target> ("app-local" deployment), so exported games also run on PCs that
# don't have the VC++ Redistributable installed.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries)

function(lumen_deploy_msvc_runtime target)
    if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}
                    "$<TARGET_FILE_DIR:${target}>"
            COMMENT "Copying MSVC runtime for ${target}"
            VERBATIM)
    endif()
endfunction()
