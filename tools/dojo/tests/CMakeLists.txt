# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Tests that start the Dojo itself, with its live loader

find_package(Qt6 REQUIRED COMPONENTS Core Test)

add_executable(tst_dojo_end tst_dojo_end.cpp)
set_target_properties(tst_dojo_end PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_dojo_end PRIVATE
    DOJO_BIN="$<TARGET_FILE:claydojo>"
)
target_link_libraries(tst_dojo_end PRIVATE
    Qt6::Core
    Qt6::Test
)
add_dependencies(tst_dojo_end claydojo clayliveloader clay_qml_modules)
add_test(NAME dojo_end COMMAND tst_dojo_end)
# The loader's label by hand: the test does not name the program in its command
set_tests_properties(dojo_end PROPERTIES
    LABELS "dojo;integration;tools/loader"
    ENVIRONMENT "QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
    PROCESSORS 2
    TIMEOUT 240
)

# Both say what they were built from (#788)
foreach(_program claydojo clayliveloader)
    add_test(NAME ${_program}_version COMMAND ${_program} --version)
    set_tests_properties(${_program}_version PROPERTIES
        LABELS "dojo;tools/loader;tools/session"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        PASS_REGULAR_EXPRESSION " [0-9.]+, commit ([0-9a-f]+|unknown)"
        TIMEOUT 60)
endforeach()

# A scene with a shader of its own in a real window, the shader changed, and an
# agent's service to connect to (#786). dojo-package.yml runs the same on the
# packaged Dojo. Not on Linux: CI has no screen there, and without one no shader
# is drawn.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND TARGET clayagent_scripted AND (WIN32 OR APPLE))
    add_test(NAME dojo_scene
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_dojo_scene_test.py
                --dojo $<TARGET_FILE:claydojo>
    )
    set_tests_properties(dojo_scene PROPERTIES
        LABELS "dojo;integration;render;tools/loader;tools/agent;tools/common"
        ENVIRONMENT "CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        PROCESSORS 2
        TIMEOUT 240
    )
endif()
