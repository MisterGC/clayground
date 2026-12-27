# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

# On a Quest: the target xr_cad_make_apk. On the desktop: a window, or a
# headset or simulator with --xr. show.sh starts each with a file of your own.
clay_app( xr_cad

    VERSION 1.0
    QUEST

    LINK_LIBS
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DXr

    QML_FILES
        Main.qml
        Sandbox.qml
        Headset.qml
        HandLabel.qml
        Stage.qml

    # Written by make_pulley.py; run it again after changing the script
    RES_FILES
        pulley.dxf
)

if (BUILD_TESTING AND NOT (ANDROID OR IOS OR EMSCRIPTEN))
    # The scale and where it puts the file; nothing is drawn.
    include (claytest)
    clay_add_qml_test(xr_cad_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)

    find_package(Python3 COMPONENTS Interpreter)
    if (Python3_FOUND)
        add_test(NAME xr_cad_drawing
            COMMAND ${CMAKE_COMMAND}
                    -DPYTHON=${Python3_EXECUTABLE}
                    -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/make_pulley.py
                    -DDRAWING=${CMAKE_CURRENT_SOURCE_DIR}/pulley.dxf
                    -DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/drawing-check
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/../cad/tests/check_drawing.cmake)
        set_tests_properties(xr_cad_drawing PROPERTIES LABELS "unit")
    endif()
endif()
