cmake_minimum_required(VERSION 3.16)
project(clayliveloader LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Quick QuickControls2 QuickWidgets Qml)

add_executable(${PROJECT_NAME}
    main.cpp
    qmlres.qrc
    agentmode.cpp
    agentmode.h
    agentmouse.cpp
    agentmouse.h
    agentcarry.cpp
    agentcarry.h
    agentglide.cpp
    agentglide.h
    agentoutcome.cpp
    agentoutcome.h
    agentpicture.cpp
    agentpicture.h
    agentplace.cpp
    agentplace.h
    agentpresence.cpp
    agentpresence.h
    agentstay.cpp
    agentstay.h
    agentview.cpp
    agentview.h
    talkkey.cpp
    talkkey.h
    clayannotationstore.cpp
    clayannotationstore.h
    clayinspector.cpp
    clayinspector.h
    claycontrols.cpp
    claycontrols.h
    clayliveloader.cpp
    clayliveloader.h
    hotreloadcontainer.cpp
    hotreloadcontainer.h
    loaderscenehost.h
    loggedat.h
    mainwindow.cpp
    mainwindow.h
    retroeffect.cpp
    retroeffect.h
    notecard.cpp
    notecard.h
    sessionmode.cpp
    sessionmode.h
    sessionpage.cpp
    sessionpage.h
    viewplace.cpp
    viewplace.h
    xrmode.cpp
    xrmode.h
    main.qml
)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
target_compile_definitions(${PROJECT_NAME} PRIVATE $<$<OR:$<CONFIG:Debug>,$<CONFIG:RelWithDebInfo>>:QT_QML_DEBUG>)

target_link_libraries(${PROJECT_NAME}
PRIVATE
  claytoolscommon
  clayscene
  claysession
  clayagent
  Qt::Core
  Qt::Quick
  Qt::QuickControls2
  Qt::QuickWidgets
  Qt::Qml
)

# A sandbox can record (#760), and macOS asks with this text
include(claymicrophone)
clay_allow_microphone(${PROJECT_NAME} "The Dojo records what you ask its agent, and a sandbox that runs in it can record what you say.")

if(NOT EMSCRIPTEN AND BUILD_TESTING)
    add_subdirectory(tests)
endif()

