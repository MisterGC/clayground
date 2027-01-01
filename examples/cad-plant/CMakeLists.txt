# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

# A large CAD model to walk through (#856). On a Quest: the target
# cad_plant_make_apk. On the desktop: a window, or a headset or simulator with
# --xr. measure.py measures how fast a headset draws it.
clay_app( cad_plant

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
        Hall.qml
        Measure.qml

    # Written by the script below; run it again after a change of it
    RES_FILES
        plant.dxf
)

if (BUILD_TESTING AND NOT (ANDROID OR IOS OR EMSCRIPTEN))
    include (claytest)
    # The plant is read, and the mouse finds its parts; nothing is drawn
    clay_add_qml_test(cad_plant_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)

    find_package(Python3 COMPONENTS Interpreter)
    if (Python3_FOUND)
        add_test(NAME cad_plant_drawing
            COMMAND ${CMAKE_COMMAND}
                    -DPYTHON=${Python3_EXECUTABLE}
                    -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/make_plant.py
                    -DDRAWING=${CMAKE_CURRENT_SOURCE_DIR}/plant.dxf
                    -DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/drawing-check
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/../cad/tests/check_drawing.cmake)
        set_tests_properties(cad_plant_drawing PROPERTIES LABELS "unit;plugins/clay_cad")
        # Its stand-in for adb is a script that Windows would not start
        if (NOT WIN32)
            add_test(NAME cad_plant_measure
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_measure_test.py)
            set_tests_properties(cad_plant_measure PROPERTIES LABELS "unit;tools/quest-run")
        endif()
    endif()
endif()
