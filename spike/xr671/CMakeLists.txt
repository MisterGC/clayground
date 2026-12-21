# (c) Clayground Contributors - MIT License, see "LICENSE" file
# Throwaway (#671): one probe app for the ten VR questions, built on its own
# against a Qt kit - the macOS kit for Meta's simulator and OXRSys, the
# Android kit for the Quest 3. Not part of the clayground build.
#
# Clayground.Canvas3D is compiled into the app from plugins/clay_canvas3d, as
# a static QML module of the same URI: a Quest build of the whole of
# clayground (llama.cpp, libdatachannel, the stale Android branch of
# clay_app) is the work of #672, and the questions only need the 3D types.
cmake_minimum_required(VERSION 3.21)
project(xr_probe LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.11 REQUIRED COMPONENTS
    Core Gui Quick Quick3D Quick3DXr Quick3DPhysics Concurrent Network)
qt6_policy(SET QTP0001 NEW)
qt6_policy(SET QTP0002 NEW)

set(CLAY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(C3D "${CLAY_ROOT}/plugins/clay_canvas3d")

# ---------------------------------------------------------------- Canvas3D

include("${CLAY_ROOT}/cmake/clayshader.cmake")
clay_compose_shader(box3d.frag
    PARTS "${C3D}/box3d_edges.glsl" "${C3D}/box3d_main.glsl" "${C3D}/box3d_toon.glsl")

file(GLOB c3d_cpp "${C3D}/src/*.cpp" "${C3D}/src/*.h")
# OrbitCamera3D and OrbitInput3D pull in Clayground.World; none of the scenes
# needs them.
set(c3d_qml_names
    Box3D BoxLine3D ComfortVignette3D Connector3D ConnectorLayer3D Label3D
    Locomotion3D Label3DRegistry LabelBatch3D PathLabel3D Line3D LineBatch3D
    MultiLine3D Poly3D VoxelMap DynamicVoxelMap StaticVoxelMap PerfHud
    BenchLogger)
set(c3d_qml)
foreach(n ${c3d_qml_names})
    list(APPEND c3d_qml "${C3D}/${n}.qml")
    set_source_files_properties("${C3D}/${n}.qml" PROPERTIES QT_RESOURCE_ALIAS "${n}.qml")
endforeach()
set_source_files_properties("${C3D}/Label3DRegistry.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set(c3d_res)
foreach(n line_batch.frag line_batch.vert line_batch_shadow.frag label_batch.frag
          label_batch.vert label_pill.frag label_pill.vert path_word.frag path_word.vert
          voxel_map.frag voxel_map.vert box3d.vert poly3d.frag poly3d.vert
          comfort_vignette.frag comfort_vignette.vert)
    list(APPEND c3d_res "${C3D}/${n}")
    set_source_files_properties("${C3D}/${n}" PROPERTIES QT_RESOURCE_ALIAS "${n}")
endforeach()
list(APPEND c3d_res "${box3d_SHADER}")

qt_add_qml_module(probe_canvas3d
    URI Clayground.Canvas3D
    VERSION 1.0
    STATIC
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/Clayground/Canvas3D"
    SOURCES ${c3d_cpp}
    QML_FILES ${c3d_qml}
    RESOURCES ${c3d_res}
    NO_CACHEGEN
)
target_include_directories(probe_canvas3d PRIVATE "${C3D}/src"
    "${CLAY_ROOT}/thirdparty/earcut/include")
target_link_libraries(probe_canvas3d PRIVATE
    Qt::Core Qt::Quick Qt::Quick3D Qt::Qml Qt::Concurrent)

# ---------------------------------------------------------------- the app

qt_add_executable(xr_probe MANUAL_FINALIZATION main.cpp trimesh.cpp trimesh.h)
set_target_properties(xr_probe PROPERTIES MACOSX_BUNDLE TRUE)
target_link_libraries(xr_probe PRIVATE
    Qt::Core Qt::Gui Qt::Quick Qt::Quick3D Qt::Quick3DXr Qt::Quick3DPhysics
    Qt::Network probe_canvas3dplugin)

qt_add_qml_module(xr_probe
    URI XrProbe
    VERSION 1.0
    QML_FILES
        XrMain.qml
        DeskMain.qml
        ProbeHud.qml
        scenes/card.qml
        scenes/voxel.qml
        scenes/mesh.qml
        scenes/comfort.qml
        scenes/scale.qml
        scenes/walls.qml
    RESOURCES
        scenes/opaque_shell.vert
        scenes/opaque_shell.frag
        scenes/burn.vert
        scenes/burn.frag
    NO_RESOURCE_TARGET_PATH
    NO_CACHEGEN
)

if(ANDROID)
    set_property(TARGET xr_probe APPEND PROPERTY
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    # Meta's store asks for target level 34 (groundwork D11); the Quest 3
    # here runs 34.
    set_property(TARGET xr_probe PROPERTY QT_ANDROID_TARGET_SDK_VERSION 34)
endif()

qt_import_qml_plugins(xr_probe)
qt_finalize_executable(xr_probe)
