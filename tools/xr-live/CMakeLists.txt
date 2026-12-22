# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# xr_live: shows a sandbox from the Mac in the headset and reloads it when a
# file changes (#676). Started by tools/quest-run/quest-run --sbx. On a desktop
# it runs in a VR runtime there, for checking it without a headset.
include(clayapp)

clay_app(xr_live

    VERSION 1.0
    APP_NAME "Clayground Live"
    QUEST
    DEVELOPMENT

    CUSTOM_MAIN
        ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp

    SOURCES
        livescene.cpp
        livescene.h
        livesource.cpp
        livesource.h

    LINK_LIBS
        Qt::Core
        Qt::Network
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DPhysics
        Qt::Quick3DXr
        clayscene

    QML_FILES
        LiveStage.qml
        QmlModules.qml
)

# The copy and the scene, against a stand-in for the Mac and the headset. It
# imports the built modules, which the tests on Windows cannot yet (#192).
if(BUILD_TESTING AND NOT (ANDROID OR WIN32))
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_xr_live
        tests/tst_xrlive.cpp
        livescene.cpp
        livescene.h
        livesource.cpp
        livesource.h
    )
    target_include_directories(tst_xr_live PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_xr_live PRIVATE
        clayscene Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::Test)
    add_dependencies(tst_xr_live clay_qml_modules)
    add_test(NAME xr_live COMMAND tst_xr_live)
    set_tests_properties(xr_live PROPERTIES
        LABELS "tools;plugins/clay_xr"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/bin/qml"
        TIMEOUT 120)
endif()
