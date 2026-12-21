# (c) Clayground Contributors - MIT License, see "LICENSE" file
# Throwaway (#698): the room of examples/locomotion inside an XrView, built
# on its own against a Qt kit and run with clayground's build/bin/qml on the
# QML import path. Not part of the clayground build.
cmake_minimum_required(VERSION 3.16)
project(xr_locomotion LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick Quick3D Quick3DXr)
qt6_policy(SET QTP0002 NEW)

qt_add_executable(xr_locomotion MANUAL_FINALIZATION main.cpp)
set_target_properties(xr_locomotion PROPERTIES MACOSX_BUNDLE TRUE)
target_link_libraries(xr_locomotion PRIVATE
    Qt::Core Qt::Gui Qt::Quick Qt::Quick3D Qt::Quick3DXr)
qt_add_qml_module(xr_locomotion
    URI XrLocomotion
    VERSION 1.0
    QML_FILES main.qml
    NO_RESOURCE_TARGET_PATH
)
qt_finalize_executable(xr_locomotion)
