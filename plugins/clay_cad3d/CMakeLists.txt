# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Cad3d: shows a CAD file in a 3D scene (#664).
#
# A module of its own, apart from Clayground.Cad, because it needs Qt Quick 3D,
# which is under the GPL: an app that only reads a file imports Clayground.Cad
# and links none of it. This module takes the reader's packed buffers through
# CadFile's QML API and links nothing of the reader's C++.

include(clayplugin)

clay_plugin(Cad3d
    VERSION 1.0
    SOURCES
        cadmeshgeometry.cpp
        cadmeshgeometry.h
    QML_FILES
        CadView3D.qml
    LINK_LIBS
        Qt::Core
        Qt::Gui
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
