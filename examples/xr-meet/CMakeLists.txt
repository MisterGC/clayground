# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

# On a Quest: the target xr_meet_make_apk. On the desktop: a window, or a
# headset or simulator with --xr.
clay_app( xr_meet

    VERSION 1.0
    APP_NAME "Clayground Meet"
    # To be found on the Wi-Fi: LanRooms says why
    ANDROID_PERMISSIONS CHANGE_WIFI_MULTICAST_STATE
    QUEST

    LINK_LIBS
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DXr

    QML_FILES
        Main.qml
        Sandbox.qml
        Headset.qml
        Place.qml
        Meeting.qml
        MeetBoard.qml
        Person.qml
        Report.qml
        AutoJoin.qml
        poses.js
)

# Two of them in one process, over a real connection, and the parts by
# themselves. No picture is needed.
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    include (claytest)
    clay_add_qml_test(xr_meet_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    # Real connections, two or three nodes at a time, held against the clock:
    # room for them among ctest's parallel slots, and a repeat in CI, as for
    # the other network tests
    set_property(TEST qml_xr_meet_qml APPEND PROPERTY LABELS "network" "integration")
    set_tests_properties(qml_xr_meet_qml PROPERTIES PROCESSORS 3)
endif()
