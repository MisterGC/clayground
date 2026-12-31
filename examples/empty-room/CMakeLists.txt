# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# No app: the room is for the Dojo, where the agent is who fills it.
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    include (claytest)
    clay_add_qml_test(empty_room_qml IMPORTS_BUILT_MODULE
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    # It reads the pages the agent looks things up in (#801)
    set_property(TEST qml_empty_room_qml APPEND PROPERTY LABELS "tools/agent")
    # What is built there can sound, and nobody is to hear a test
    set_property(TEST qml_empty_room_qml APPEND PROPERTY ENVIRONMENT
        "CLAY_SOUND_MUTE=1" "CLAY_MICROPHONE_FILE=${CMAKE_CURRENT_SOURCE_DIR}/../xr-voice/chime.wav")
    if (TARGET ClayXr)
        clay_add_qml_test(empty_room_xr IMPORTS_BUILT_MODULE
            DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests-xr)
        # It is not to wake a VR runtime
        set_property(TEST qml_empty_room_xr APPEND PROPERTY ENVIRONMENT
            "XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json" "XR_LOADER_DEBUG=none"
            "CLAY_SOUND_MUTE=1")
    endif()
endif()
