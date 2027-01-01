# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Cad: reads CAD files into a model a scene can draw (#663).

find_package(Qt6 REQUIRED COMPONENTS Core)

# The reader and its model need Qt Core alone - no Qt Quick 3D, which is
# under the GPL - so a 2D app or a tool can read a file without it. Static
# and position independent, so the shared plugin on desktop links it as well
# as a static WASM/iOS build, and a 3D view links it as Clayground::CadModel.
add_library(ClayCadModel STATIC
    src/body.cpp
    src/body.h
    src/drawing.h
    src/dxfreader.cpp
    src/dxfreader.h
    src/dxfwriter.cpp
    src/dxfwriter.h
    src/rayindex.cpp
    src/rayindex.h
    src/readyfile.cpp
    src/readyfile.h
    src/sab.cpp
    src/sab.h
    src/triangulation.cpp
    src/triangulation.h
    src/vec3.h)
add_library(Clayground::CadModel ALIAS ClayCadModel)
target_include_directories(ClayCadModel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ClayCadModel PUBLIC Qt6::Core)
target_compile_features(ClayCadModel PUBLIC cxx_std_17)
set_target_properties(ClayCadModel PROPERTIES POSITION_INDEPENDENT_CODE ON)
# What a file that is ready to draw was made with (#856): an update may read more
# out of the same CAD file. Raise the number when the reader changes within a
# version.
target_compile_definitions(ClayCadModel PRIVATE
    CLAY_CAD_READER="${CLAYGROUND_PROJECT_VERSION}-1")

include(clayplugin)

# CadFile: the model for QML. Qt Quick is not linked either - the type
# reports and hands over buffers, a view draws them.
clay_plugin(Cad
    VERSION 1.0
    SOURCES
        cadfile.cpp
        cadfile.h
    LINK_LIBS
        Qt::Core
        Qt::Gui
        Qt::Qml
        Clayground::CadModel
)

if(BUILD_TESTING)
    add_subdirectory(tests)

    include(claytest)
    # IMPORTS_BUILT_MODULE: CadFile is C++, so the suite loads the built
    # module from bin/qml (#192).
    clay_add_qml_test(cad_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml)
endif()
