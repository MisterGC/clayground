# (c) Clayground Contributors - MIT License, see "LICENSE" file
include (clayapp)

# On a Quest: the target xr_voice_make_apk. On the desktop: a window, or a
# headset or simulator with --xr.
clay_app( xr_voice

    VERSION 1.0
    APP_NAME "Clayground Voice"
    MICROPHONE "It records what you say while you hold the button, and plays it to you. It keeps nothing."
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
        Booth.qml
        Board.qml

    RES_FILES
        chime.wav
)

# With a file in place of the microphone, and without a sound
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    include (claytest)
    clay_add_qml_test(xr_voice_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_property(TEST qml_xr_voice_qml APPEND PROPERTY ENVIRONMENT
        "CLAY_SOUND_MUTE=1" "CLAY_MICROPHONE_FILE=${CMAKE_CURRENT_SOURCE_DIR}/chime.wav"
        "XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json" "XR_LOADER_DEBUG=none")
endif()
