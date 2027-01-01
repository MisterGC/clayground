# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Tests of Clayground.Cad3d (#664).

find_package(Qt6 REQUIRED COMPONENTS Test Gui Qml Quick Quick3D)

# The mesh builder is a free function on byte arrays, tested without a scene.
# Quick3D is linked only because the same file holds the QQuick3DGeometry, the
# reader to build a crafted file's mesh.
add_executable(tst_clay_cad3d_mesh
    tst_cadmeshgeometry.cpp
    ../cadmeshgeometry.cpp)
set_target_properties(tst_clay_cad3d_mesh PROPERTIES AUTOMOC ON)
target_include_directories(tst_clay_cad3d_mesh PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(tst_clay_cad3d_mesh PRIVATE
    Clayground::CadModel Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick3D Qt6::Test)
add_test(NAME clay_cad3d_mesh COMMAND tst_clay_cad3d_mesh)
# Constructs a QQuick3DGeometry, so it needs a QGuiApplication, never a display.
set_tests_properties(clay_cad3d_mesh PROPERTIES
    LABELS "clay_cad3d;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# What a drawing is merged into, on plain data
add_executable(tst_clay_cad3d_build
    tst_cadbuild.cpp
    ../cadbuild.cpp
    ../cadmeshgeometry.cpp)
set_target_properties(tst_clay_cad3d_build PROPERTIES AUTOMOC ON)
target_include_directories(tst_clay_cad3d_build PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_definitions(tst_clay_cad3d_build PRIVATE
    CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/../../clay_cad/tests/data")
target_link_libraries(tst_clay_cad3d_build PRIVATE
    Clayground::CadModel Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick3D Qt6::Test)
add_test(NAME clay_cad3d_build COMMAND tst_clay_cad3d_build)
set_tests_properties(clay_cad3d_build PROPERTIES LABELS "clay_cad3d;unit")

# What a headset is spared, and that nothing of it is missed in the picture
add_executable(tst_clay_cad3d_pieces
    tst_cadpieces.cpp
    ../cadbuild.cpp
    ../cadmeshgeometry.cpp
    ../cadpieces.cpp
    ../cadpieces.h)
set_target_properties(tst_clay_cad3d_pieces PROPERTIES AUTOMOC ON)
target_include_directories(tst_clay_cad3d_pieces PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_definitions(tst_clay_cad3d_pieces PRIVATE
    CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/../../clay_cad/tests/data")
target_link_libraries(tst_clay_cad3d_pieces PRIVATE
    Clayground::CadModel Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick3D Qt6::Test)
add_test(NAME clay_cad3d_pieces COMMAND tst_clay_cad3d_pieces)
set_tests_properties(clay_cad3d_pieces PROPERTIES
    LABELS "clay_cad3d;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# CadView3D from QML: scale, up axis, layers, framing. No picture.
include(claytest)
clay_add_qml_test(cad3d_qml IMPORTS_BUILT_MODULE
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/qml)

# A scene saved as a CAD file and read back (#857). The types of the scene come
# from the built modules; nothing is drawn.
add_executable(tst_clay_cad3d_writer tst_cadwriter.cpp)
set_target_properties(tst_clay_cad3d_writer PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_clay_cad3d_writer PRIVATE
    CLAY_CAD3D_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
    CLAY_QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
target_link_libraries(tst_clay_cad3d_writer PRIVATE
    Clayground::CadModel Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Quick3D Qt6::Test)
add_dependencies(tst_clay_cad3d_writer clay_qml_modules)
add_test(NAME clay_cad3d_writer COMMAND tst_clay_cad3d_writer)
set_tests_properties(clay_cad3d_writer PROPERTIES
    LABELS "clay_cad3d;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_tests_properties(clay_cad3d_writer PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/bin")
endif()

# What ezdxf and LibreDWG say about that file, the labels in it among it. Skipped
# without them: see the same test of Clayground.Cad.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND NOT EMSCRIPTEN)
    add_test(NAME clay_cad3d_second_program
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../../clay_cad/tests/second_program.py
                $<TARGET_FILE:tst_clay_cad3d_writer>)
    set_tests_properties(clay_cad3d_second_program PROPERTIES
        LABELS "clay_cad3d;plugins/clay_cad" SKIP_RETURN_CODE 77
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32)
        set_tests_properties(clay_cad3d_second_program PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/bin")
    endif()
endif()

# The picture test: scene.dxf drawn in a real window and compared with
# data/scene.png, then layers switched off and on, and the draw calls counted.
# It also holds the 200,000 triangle measurement, which runs only when
# CLAY_CAD3D_BENCH is set. It imports the built modules from bin/qml, so it
# waits for every QML module of the build.
add_executable(tst_clay_cad3d_render tst_cadview3d_render.cpp)
set_target_properties(tst_clay_cad3d_render PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_clay_cad3d_render PRIVATE
    CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/../../clay_cad/tests/data"
    CLAY_CAD3D_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
    CLAY_QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
target_link_libraries(tst_clay_cad3d_render PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Quick3D Qt6::Test)
add_dependencies(tst_clay_cad3d_render clay_qml_modules)
add_test(NAME clay_cad3d_render COMMAND tst_clay_cad3d_render)
# Needs a GPU and a window, and QSKIPs without one (offscreen, minimal); the
# platform is not pinned, so on a desktop it renders for real. The plugin it
# loads links the Clayground libraries in bin/, which Windows finds on PATH
# alone.
set_tests_properties(clay_cad3d_render PROPERTIES
    LABELS "clay_cad3d;render"
    ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1")
if(WIN32)
    set_tests_properties(clay_cad3d_render PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/bin")
endif()

# Clayground.Cad links no Qt Quick 3D, and this module does: what each target
# links, as CMake has it, checked by check_links.cmake. It reads the reader's
# targets too, so it carries that component's label as well.
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/cad_links.cmake CONTENT
"set(READER_ClayCadModel \"$<TARGET_PROPERTY:ClayCadModel,LINK_LIBRARIES>\")
set(READER_ClayCad \"$<TARGET_PROPERTY:ClayCad,LINK_LIBRARIES>\")
set(READER_ClayCadplugin \"$<TARGET_PROPERTY:ClayCadplugin,LINK_LIBRARIES>\")
set(VIEW \"$<TARGET_PROPERTY:ClayCad3d,LINK_LIBRARIES>\")
")
add_test(NAME clay_cad3d_links
    COMMAND ${CMAKE_COMMAND} -DLINKS=${CMAKE_CURRENT_BINARY_DIR}/cad_links.cmake
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_links.cmake)
set_tests_properties(clay_cad3d_links PROPERTIES LABELS "clay_cad3d;unit;plugins/clay_cad")
