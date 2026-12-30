cmake_minimum_required(VERSION 3.16)
project(claydojo LANGUAGES CXX)

set(THREADS_PREFER_PTHREAD_FLAG ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Quick QuickWidgets Quick3D Quick3DPhysics)
find_package(Threads REQUIRED)

add_executable(${PROJECT_NAME}
    claydojo.cpp
    main.cpp
    quitonsignal.cpp
    quitonsignal.h
    main.qml
    res.qrc
)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)

target_link_libraries(${PROJECT_NAME}
PRIVATE
  claytoolscommon
  clayscene
  claysession
  clayagent
  Qt::Core
  Qt::Quick
  Qt::QuickWidgets
  Qt::Quick3D
  Qt::Quick3DPhysics
  Threads::Threads
)

# A sandbox can record (#760), and macOS asks with this text. The loader is a
# program of its own.
include(claymicrophone)
clay_allow_microphone(${PROJECT_NAME} "The Dojo records what you ask its agent, and a sandbox that runs in it can record what you say.")

# The Dojo for a computer without Qt and a compiler, with Windows (#786) or a Mac
# (#808):
#   cmake --build build --target claydojo_package
# .github/workflows/dojo-package.yml builds both and runs them on such computers.
# MyPlugin is an example's.
if(WIN32 OR APPLE)
    include(clayapppackage)
    if(APPLE)
        set(_readme package/README-macos.txt.in)
    else()
        set(_readme package/README.txt.in)
    endif()
    configure_file(${_readme} ${CMAKE_CURRENT_BINARY_DIR}/README.txt @ONLY)
    clay_app_package(${PROJECT_NAME}
        NAME ClaygroundDojo
        PROGRAMS clayliveloader
        QT_TOOLS qsb
        QML_DIRS package . ../loader ../session
        WITHOUT MyPlugin
        FILES ${CMAKE_CURRENT_BINARY_DIR}/README.txt ${CMAKE_BINARY_DIR}/clay_commit/commit.txt
        LICENSES)
endif()

if(NOT EMSCRIPTEN AND BUILD_TESTING)
    add_subdirectory(tests)
endif()
