# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# xr_live: shows a sandbox from the Mac in the headset and reloads it when a
# file changes (#676). Started by tools/quest-run/quest-run --sbx, or from the
# headset's library to join somebody's session (#743). On a desktop
# it runs in a VR runtime there, for checking it without a headset.
include(clayapp)

clay_app(xr_live

    VERSION 1.0
    # Until the next release beside the one of v2026.16, whose sessions this one
    # cannot join. With the release both lines go back to
    #   APP_NAME "Clayground Live"
    # and the id org.clayground.xr_live (#762).
    APP_ID org.clayground.xr_live_preview
    APP_NAME "Clayground Live Preview"
    # For a sandbox that is found on the Wi-Fi with LanRooms
    ANDROID_PERMISSIONS CHANGE_WIFI_MULTICAST_STATE
    MICROPHONE "A sandbox you look at can record what you say."
    QUEST
    DEVELOPMENT

    CUSTOM_MAIN
        ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp

    SOURCES
        joining.cpp
        joining.h
        livescene.cpp
        livescene.h

    LINK_LIBS
        Qt::Core
        Qt::Network
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DPhysics
        Qt::Quick3DXr
        clayscene
        claysession

    QML_FILES
        JoinBoard.qml
        LiveStage.qml
        QmlModules.qml
)

# The copy and the scene, against a stand-in for the Mac and the headset. It
# imports the built modules, and lies in bin/ as their libraries do, which is
# where Windows looks for them (#785).
if(BUILD_TESTING AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_xr_live
        tests/tst_xrlive.cpp
        joining.cpp
        joining.h
        livescene.cpp
        livescene.h
    )
    target_include_directories(tst_xr_live PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_xr_live PRIVATE
        clayscene claysession Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::Test)
    # A session over the internet (#796) meets at one of the test's own
    if(TARGET claysession_meeting)
        target_link_libraries(tst_xr_live PRIVATE claysession_meeting)
        target_compile_definitions(tst_xr_live PRIVATE CLAY_MEETING_SERVER)
    endif()
    add_dependencies(tst_xr_live clay_qml_modules)
    add_test(NAME xr_live COMMAND tst_xr_live)
    set_tests_properties(xr_live PROPERTIES
        LABELS "tools;plugins/clay_xr;plugins/clay_network"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/bin/qml;XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none"
        PROCESSORS 2
        TIMEOUT 120)
endif()

# The app's own stage, without a headset: as in plugins/clay_xr, the runtime
# named here does not exist, so no simulator is opened
if(NOT ANDROID)
    include(claytest)
    clay_add_qml_test(xr_live_stage IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_property(TEST qml_xr_live_stage APPEND PROPERTY ENVIRONMENT
        "XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none")
endif()
