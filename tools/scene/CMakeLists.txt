cmake_minimum_required(VERSION 3.16)
project (clayscene)

# Scene access shared by every host of a loaded sandbox: the dojo
# (QQuickWidget), clayrender (render-control window) and, later, the web
# runtime (QQuickWindow). Core/Gui/Qml/Quick only - linking QtWidgets here
# would lock the web runtime out (see issue #173).
# GuiPrivate: QRhi is what a picture is read with where nothing can be grabbed (#798).
find_package(Qt6 REQUIRED COMPONENTS Core Gui GuiPrivate Qml Quick)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

add_library (${PROJECT_NAME} STATIC
    clayanchor.cpp
    clayanchor.h
    clayannotations.cpp
    clayannotations.h
    claycadsave.cpp
    claycadsave.h
    clayinspect.cpp
    clayinspect.h
    claysandboxname.cpp
    claysandboxname.h
    clayscenecapture.cpp
    clayscenecapture.h
    clayscenehost.cpp
    clayscenehost.h
    clayscenequery.cpp
    clayscenequery.h
    claysettle.cpp
    claysettle.h
    claystorage.cpp
    claystorage.h
    claythings.cpp
    claythings.h
)

target_include_directories(${PROJECT_NAME} PUBLIC .)
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
target_link_libraries(${PROJECT_NAME}
PUBLIC
  Qt::Core
  Qt::Gui
  Qt::Qml
  Qt::Quick
PRIVATE
  Qt::GuiPrivate
)

# With it a thing in a 3D scene is measured by its mesh and not by its box (#771).
# Public, as whoever links this library links Qt itself.
find_package(Qt6 COMPONENTS Quick3D QUIET)
if(TARGET Qt6::Quick3D)
    target_link_libraries(${PROJECT_NAME} PUBLIC Qt::Quick3D)
    target_compile_definitions(${PROJECT_NAME} PRIVATE CLAY_SCENE_QUICK3D)
endif()

# The top level calls enable_testing() but not include(CTest), so BUILD_TESTING
# is undefined unless somebody sets it - default it to on, like the other tests.
if(NOT (EMSCRIPTEN OR ANDROID) AND (NOT DEFINED BUILD_TESTING OR BUILD_TESTING))
    add_subdirectory(tests)
endif()
