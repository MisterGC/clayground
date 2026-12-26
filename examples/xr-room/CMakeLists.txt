# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

# On a Quest: the target xr_room_make_apk. On the desktop: a window, or a
# headset or simulator with --xr.
clay_app( xr_room

    VERSION 1.0
    APP_NAME "Clayground Room"
    QUEST

    LINK_LIBS
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DPhysics
        Qt::Quick3DXr

    QML_FILES
        Main.qml
        Sandbox.qml
        Headset.qml
        Room.qml
        Course.qml
        CourseArrow.qml
        MarkBoard.qml

    RES_FILES
        course_arrow.vert
        course_arrow.frag
)

# How long the room's ball falls, and whether the comfort check can be walked:
# measured in the simulation, so no picture is needed.
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    include (claytest)
    clay_add_qml_test(xr_room_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
endif()
