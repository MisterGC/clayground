# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Tests of Clayground.Cad3d (#664).

find_package(Qt6 REQUIRED COMPONENTS Test Gui Qml Quick Quick3D)

# The mesh builder is a free function on byte arrays, tested without a scene.
# Quick3D is linked only because the same file holds the QQuick3DGeometry.
add_executable(tst_clay_cad3d_mesh
    tst_cadmeshgeometry.cpp
    ../cadmeshgeometry.cpp)
set_target_properties(tst_clay_cad3d_mesh PROPERTIES AUTOMOC ON)
target_include_directories(tst_clay_cad3d_mesh PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(tst_clay_cad3d_mesh PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick3D Qt6::Test)
add_test(NAME clay_cad3d_mesh COMMAND tst_clay_cad3d_mesh)
# Constructs a QQuick3DGeometry, so it needs a QGuiApplication, never a display.
set_tests_properties(clay_cad3d_mesh PROPERTIES
    LABELS "clay_cad3d;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# CadView3D from QML: scale, up axis, layers, framing. No picture.
include(claytest)
clay_add_qml_test(cad3d_qml IMPORTS_BUILT_MODULE
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/qml)
