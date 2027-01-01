# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Cad3d: shows a CAD file in a 3D scene (#664), and writes a scene
# as one (#857).
#
# A module of its own, apart from Clayground.Cad, because it needs Qt Quick 3D,
# which is under the GPL: an app that only reads a file imports Clayground.Cad
# and links none of it. This module takes the reader's packed buffers through
# CadFile's QML API, and what it writes again through the interface
# DrawingSource: of Clayground.Cad itself it links nothing, only the model and
# the writer, which are a static library of Qt Core alone.

include(clayplugin)

clay_plugin(Cad3d
    VERSION 1.0
    SOURCES
        cadbuild.cpp
        cadbuild.h
        cadmeshgeometry.cpp
        cadmeshgeometry.h
        cadpieces.cpp
        cadpieces.h
        cadscene.cpp
        cadscene.h
        cadwriter.cpp
        cadwriter.h
    QML_FILES
        CadView3D.qml
    LINK_LIBS
        Qt::Core
        Qt::Gui
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        # What reads a .mesh file, and with it Qt's own shapes such as "#Cube"
        Qt::Quick3DUtilsPrivate
        Clayground::CadModel
)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
