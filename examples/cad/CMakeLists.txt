# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

clay_app( cad

    VERSION 1.0

    LINK_LIBS
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::Quick3D

    QML_FILES
        Main.qml
        Sandbox.qml

    # Written by make_pavilion.py; run it again after changing the script
    RES_FILES
        pavilion.dxf
)

if(BUILD_TESTING AND NOT (ANDROID OR IOS OR EMSCRIPTEN))
    # The sandbox on the minimal platform: the drawing is read, the layer
    # list and the scale slider do what they say. Nothing is drawn.
    include(claytest)
    clay_add_qml_test(cad_example IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)

    # pavilion.dxf is what make_pavilion.py writes, so the script stays the
    # way to change the drawing.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME cad_example_drawing
            COMMAND ${CMAKE_COMMAND}
                    -DPYTHON=${Python3_EXECUTABLE}
                    -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/make_pavilion.py
                    -DDRAWING=${CMAKE_CURRENT_SOURCE_DIR}/pavilion.dxf
                    -DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/drawing-check
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_drawing.cmake)
        set_tests_properties(cad_example_drawing PROPERTIES LABELS "unit")
    endif()
endif()
