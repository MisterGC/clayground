# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Xr: a 3D scene in a VR headset (#672).
#
# The one module that imports Qt's VR module, Qt Quick 3D Xr, which is a
# preview in Qt and not in every kit. plugins/CMakeLists.txt adds this
# directory only when the module is there; nothing else may depend on it.

include(clayplugin)

clay_plugin(Xr
    VERSION 1.0
    SOURCES
        keepawake.cpp
        keepawake.h
        notefile.cpp
        notefile.h
        notefiles.h
    RESOURCES
        hand_ray.vert
        hand_ray.frag
        monitor_frame.vert
        monitor_frame.frag
        monitor_screen.vert
        monitor_screen.frag
        note_mark.vert
        note_mark.frag
    QML_FILES
        ComfortPanel.qml
        ComfortSettings.qml
        EyeProbe.qml
        HandRay.qml
        LaserPointer.qml
        MonitorFrame.qml
        NoteMarks.qml
        NotePanel.qml
        SceneNotes.qml
        SpeechSign.qml
        StillScreen.qml
        XrScene.qml
        XrStage.qml
        XrSticks.qml
    LINK_LIBS
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DXr
)

if(APPLE AND NOT IOS)
    target_link_libraries(ClayXr PRIVATE "-framework CoreFoundation" "-framework Foundation" objc)
endif()

# The stick logic by itself, and the host without a headset. The runtime named
# here does not exist, so the suite never opens a session in a simulator or a
# headset that happens to be on. Without one Qt asks it for news on every
# frame, and the OpenXR loader reports each failure: 40 MB in a run (#700).
include(claytest)
clay_add_qml_test(xr_qml IMPORTS_BUILT_MODULE
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
set_property(TEST qml_xr_qml APPEND PROPERTY ENVIRONMENT
    "XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none"
    "CLAY_MICROPHONE_FILE=${CMAKE_CURRENT_SOURCE_DIR}/../clay_sound/demo/sound.wav")

# The files notes are kept in (#735), also when the app is killed meanwhile
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_xr_notefile tests/tst_notefile.cpp notefile.cpp notefile.h)
    set_target_properties(tst_xr_notefile PROPERTIES AUTOMOC ON)
    target_include_directories(tst_xr_notefile PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_xr_notefile PRIVATE Qt6::Core Qt6::Qml Qt6::Test)
    add_test(NAME xr_notefile COMMAND tst_xr_notefile)
    set_tests_properties(xr_notefile PROPERTIES LABELS "xr;unit")
endif()

# The picture on the still screen (#706), with the platform's graphics API and
# with OpenGL, which a Quest app uses and where a view's picture is stored the
# other way up.
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_xr_stillscreen tests/tst_stillscreen.cpp)
    set_target_properties(tst_xr_stillscreen PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_xr_stillscreen PRIVATE
        XR_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        CANVAS3D_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../clay_canvas3d"
    )
    target_link_libraries(tst_xr_stillscreen PRIVATE
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Quick3D Qt6::Test
    )
    foreach(_api native opengl)
        add_test(NAME xr_stillscreen_${_api} COMMAND tst_xr_stillscreen)
        set_tests_properties(xr_stillscreen_${_api} PROPERTIES
            LABELS "xr;render"
            ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1")
    endforeach()
    set_property(TEST xr_stillscreen_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")

    # What XrStage takes over from a window is drawn in its place (#700). It
    # imports the built modules, which the tests on Windows cannot yet (#192).
    if(NOT WIN32)
        add_executable(tst_xr_handover tests/tst_handover.cpp)
        set_target_properties(tst_xr_handover PROPERTIES AUTOMOC ON)
        target_compile_definitions(tst_xr_handover PRIVATE
            QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
        target_link_libraries(tst_xr_handover PRIVATE
            Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
        )
        add_dependencies(tst_xr_handover clay_qml_modules)
        add_test(NAME xr_handover COMMAND tst_xr_handover)
        set_tests_properties(xr_handover PROPERTIES
            LABELS "xr;render"
            ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1;XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none")

        # The marks and texts of notes (#735), which need the built modules, too
        add_executable(tst_xr_notemarks tests/tst_notemarks.cpp)
        set_target_properties(tst_xr_notemarks PROPERTIES AUTOMOC ON)
        target_compile_definitions(tst_xr_notemarks PRIVATE
            QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
        target_link_libraries(tst_xr_notemarks PRIVATE
            Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
        )
        add_dependencies(tst_xr_notemarks clay_qml_modules)
        foreach(_api native opengl)
            add_test(NAME xr_notemarks_${_api} COMMAND tst_xr_notemarks)
            set_tests_properties(xr_notemarks_${_api} PROPERTIES
                LABELS "xr;render"
                ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1;XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none")
        endforeach()
        set_property(TEST xr_notemarks_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")

        # What shows that the microphone is open (#760), also through a wall
        add_executable(tst_xr_speechsign tests/tst_speechsign.cpp)
        set_target_properties(tst_xr_speechsign PROPERTIES AUTOMOC ON)
        target_compile_definitions(tst_xr_speechsign PRIVATE
            QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
        target_link_libraries(tst_xr_speechsign PRIVATE
            Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
        )
        add_dependencies(tst_xr_speechsign clay_qml_modules)
        foreach(_api native opengl)
            add_test(NAME xr_speechsign_${_api} COMMAND tst_xr_speechsign)
            set_tests_properties(xr_speechsign_${_api} PROPERTIES
                LABELS "xr;render"
                ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1;XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none")
        endforeach()
        set_property(TEST xr_speechsign_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")

        # What becomes of a colour a shader writes for a headset (#736). It reads
        # the picture back through Qt's own graphics layer.
        find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
        add_executable(tst_xr_encoding tests/tst_encoding.cpp)
        set_target_properties(tst_xr_encoding PROPERTIES AUTOMOC ON)
        target_compile_definitions(tst_xr_encoding PRIVATE
            QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin/qml")
        target_link_libraries(tst_xr_encoding PRIVATE
            Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::Test
        )
        add_dependencies(tst_xr_encoding clay_qml_modules)
        foreach(_api native opengl)
            add_test(NAME xr_encoding_${_api} COMMAND tst_xr_encoding)
            set_tests_properties(xr_encoding_${_api} PROPERTIES
                LABELS "xr;render"
                ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1;XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json;XR_LOADER_DEBUG=none")
        endforeach()
        set_property(TEST xr_encoding_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")
    endif()
endif()
