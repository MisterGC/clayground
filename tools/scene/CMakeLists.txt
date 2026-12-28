cmake_minimum_required(VERSION 3.16)
project (clayscene)

# Scene access shared by every host of a loaded sandbox: the dojo
# (QQuickWidget), clayrender (render-control window) and, later, the web
# runtime (QQuickWindow). Core/Gui/Qml/Quick only - linking QtWidgets here
# would lock the web runtime out (see issue #173).
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

add_library (${PROJECT_NAME} STATIC
    clayanchor.cpp
    clayanchor.h
    clayannotations.cpp
    clayannotations.h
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
)

# The top level calls enable_testing() but not include(CTest), so BUILD_TESTING
# is undefined unless somebody sets it - default it to on, like the other tests.
if(NOT (EMSCRIPTEN OR ANDROID) AND (NOT DEFINED BUILD_TESTING OR BUILD_TESTING))
    add_subdirectory(tests)
endif()
