# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

# On a Quest: the target xr_hall_make_apk. On the desktop: a window, or a
# headset or simulator with --xr.
clay_app( xr_hall

    VERSION 1.0
    APP_NAME "Clayground Hall"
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
        Hall.qml
        sizes.js

    RES_FILES
        flat.vert
        flat_many.vert
        flat.frag
)

if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    include (claytest)
    clay_add_qml_test(xr_hall_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    # One of them makes an XrScene, which is not to wake a VR runtime
    set_property(TEST qml_xr_hall_qml APPEND PROPERTY ENVIRONMENT
        "XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json" "XR_LOADER_DEBUG=none")
endif()
