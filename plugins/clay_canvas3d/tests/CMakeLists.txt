# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Unit tests for clay_canvas3d.
#
# The voxel store is a plain QObject, so it is tested straight rather than
# through the QML module: on macOS the Qt-signed qmltestrunner cannot dlopen a
# locally built plugin, which is why the .qml suite next door only ever imports
# the plugin's QML sources.

find_package(Qt6 REQUIRED COMPONENTS Test Gui Qml Quick3D)

add_executable(tst_voxelmapdata
    tst_voxelmapdata.cpp
    ../src/voxelmapdata.cpp
)

set_target_properties(tst_voxelmapdata PROPERTIES AUTOMOC ON)

target_include_directories(tst_voxelmapdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

target_link_libraries(tst_voxelmapdata PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Test
)

add_test(NAME canvas3d_voxelmapdata COMMAND tst_voxelmapdata)
set_tests_properties(canvas3d_voxelmapdata PROPERTIES LABELS "canvas3d;unit")

# The polygon mesh builder is a free function on plain Qt types, so it is
# tested the same way. Quick3D is linked only because poly3dgeometry.cpp also
# holds the QQuick3DGeometry wrapper - no scene, no window, no RHI is needed.
add_executable(tst_poly3dgeometry
    tst_poly3dgeometry.cpp
    ../src/poly3dgeometry.cpp
)

set_target_properties(tst_poly3dgeometry PROPERTIES AUTOMOC ON)

target_include_directories(tst_poly3dgeometry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

target_link_libraries(tst_poly3dgeometry PRIVATE
    earcut
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick3D
    Qt6::Test
)

add_test(NAME canvas3d_poly3dgeometry COMMAND tst_poly3dgeometry)
# Constructs a QQuick3DGeometry, so it needs a QGuiApplication - but never a
# display. Without this it tries to open one and aborts on a headless runner.
set_tests_properties(canvas3d_poly3dgeometry PROPERTIES
    LABELS "canvas3d;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Limb3D's skin (#803): closed, never folded, and where its joints are. Tested
# the same way, for the same reason.
add_executable(tst_limb3dgeometry
    tst_limb3dgeometry.cpp
    ../src/limb3dgeometry.cpp
)
set_target_properties(tst_limb3dgeometry PROPERTIES AUTOMOC ON)
target_include_directories(tst_limb3dgeometry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(tst_limb3dgeometry PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick3D
    Qt6::Test
)
add_test(NAME canvas3d_limb3dgeometry COMMAND tst_limb3dgeometry)
set_tests_properties(canvas3d_limb3dgeometry PROPERTIES
    LABELS "canvas3d;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The one test that actually renders. It guards the attribute contract behind
# the Poly3D wireframe - that barycentric coordinates smuggled through
# TangentSemantic arrive in the fragment shader untouched - which no amount of
# CPU-side checking can establish. It builds its own tiny QML module rather than
# importing Clayground.Canvas3D so that it needs no installed plugin, and points
# CustomMaterial straight at the shader sources next door.
find_package(Qt6 REQUIRED COMPONENTS Quick)

add_executable(tst_poly3dwireframe
    tst_poly3dwireframe.cpp
    ../src/poly3dgeometry.cpp
)

set_target_properties(tst_poly3dwireframe PROPERTIES AUTOMOC ON)

target_include_directories(tst_poly3dwireframe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

target_compile_definitions(tst_poly3dwireframe PRIVATE
    POLY3D_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(tst_poly3dwireframe PRIVATE
    earcut
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Quick3D
    Qt6::Test
)

add_test(NAME canvas3d_poly3dwireframe COMMAND tst_poly3dwireframe)
# Needs a GPU and a window to mean anything, and says so: under offscreen it
# QSKIPs with an explicit message rather than sampling a blank frame. The
# platform is NOT pinned here on purpose - its main() falls back to offscreen
# only when there is no display, so it still renders for real on a desktop and
# only skips where it genuinely cannot run.
set_tests_properties(canvas3d_poly3dwireframe PROPERTIES LABELS "canvas3d;render")

# The picture check of ComfortVignette3D (#669): the hole's size measured in a
# rendered frame at rest, at walking speed and during a smooth turn, and the
# grid look. The scene imports the plugin's QML sources by directory, so it
# needs no compiled plugin. Like the wireframe test it needs a GPU and a window
# and QSKIPs under offscreen; the platform is not pinned, for the same reason.
add_executable(tst_comfortvignette_render
    tst_comfortvignette_render.cpp
)

set_target_properties(tst_comfortvignette_render PROPERTIES AUTOMOC ON)

target_compile_definitions(tst_comfortvignette_render PRIVATE
    CANVAS3D_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(tst_comfortvignette_render PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Quick3D
    Qt6::Test
)

add_test(NAME canvas3d_comfortvignette_render COMMAND tst_comfortvignette_render)
set_tests_properties(canvas3d_comfortvignette_render PROPERTIES
    LABELS "canvas3d;render"
    ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1")

# LabelBatch3D's text in front of its plate (#736), with the platform's own
# graphics API and with OpenGL, which a Quest uses. It imports the built module,
# as the labels' tables are made in C++, and lies in bin/ as the module's
# libraries do, which is where Windows looks for them (#785).
# GitHub's Windows machines draw it with Direct3D only: their OpenGL is a software
# one without instancing, which labels are made of, and the test skips it there.
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
add_executable(tst_labelbatch_render tst_labelbatch_render.cpp)
set_target_properties(tst_labelbatch_render PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_labelbatch_render PRIVATE
    QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
target_link_libraries(tst_labelbatch_render PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::Test)
add_dependencies(tst_labelbatch_render clay_qml_modules)
foreach(_api native opengl)
    add_test(NAME canvas3d_labelbatch_render_${_api} COMMAND tst_labelbatch_render)
    set_tests_properties(canvas3d_labelbatch_render_${_api} PROPERTIES
        LABELS "canvas3d;render"
        ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1")
endforeach()
set_property(TEST canvas3d_labelbatch_render_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")

# What of a Limb3D reaches the picture (#803): the bent skin is drawn and picked
# where it is, and no longer where it was. It takes the built module as the test
# above does, and what a Quest uses, OpenGL, as well.
add_executable(tst_limb3d_render tst_limb3d_render.cpp)
set_target_properties(tst_limb3d_render PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_limb3d_render PRIVATE
    QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
target_link_libraries(tst_limb3d_render PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test)
add_dependencies(tst_limb3d_render clay_qml_modules)
foreach(_api native opengl)
    add_test(NAME canvas3d_limb3d_render_${_api} COMMAND tst_limb3d_render)
    set_tests_properties(canvas3d_limb3d_render_${_api} PROPERTIES
        LABELS "canvas3d;render"
        ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1")
endforeach()
set_property(TEST canvas3d_limb3d_render_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")

# Lines that pass the camera (#806): how wide they are in the picture and where
# their dashes lie. It takes the built module as the two tests above do, and
# OpenGL as well, whose clip space begins elsewhere.
add_executable(tst_linebatch_render tst_linebatch_render.cpp)
set_target_properties(tst_linebatch_render PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_linebatch_render PRIVATE
    QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
target_link_libraries(tst_linebatch_render PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::Test)
add_dependencies(tst_linebatch_render clay_qml_modules)
foreach(_api native opengl)
    add_test(NAME canvas3d_linebatch_render_${_api} COMMAND tst_linebatch_render)
    set_tests_properties(canvas3d_linebatch_render_${_api} PROPERTIES
        LABELS "canvas3d;render"
        ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1")
endforeach()
set_property(TEST canvas3d_linebatch_render_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")
