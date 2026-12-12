# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Cad: reads CAD files into a model a scene can draw (#663).

find_package(Qt6 REQUIRED COMPONENTS Core)

# The reader and its model need Qt Core alone - no Qt Quick 3D, which is
# under the GPL - so a 2D app or a tool can read a file without it. Static
# and position independent, so the shared plugin on desktop links it as well
# as a static WASM/iOS build, and a 3D view links it as Clayground::CadModel.
add_library(ClayCadModel STATIC
    src/drawing.h
    src/dxfreader.cpp
    src/dxfreader.h)
add_library(Clayground::CadModel ALIAS ClayCadModel)
target_include_directories(ClayCadModel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ClayCadModel PUBLIC Qt6::Core)
target_compile_features(ClayCadModel PUBLIC cxx_std_17)
set_target_properties(ClayCadModel PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
