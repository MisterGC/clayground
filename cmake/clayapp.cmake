# (c) Clayground Contributors - MIT License, see "LICENSE" file
include(CMakeParseArguments)

##
# `clay_app` macro defines the necessary setup to configure and
#  build a Qt application named `CLAY_APP_NAME`.
#
# Arguments:
#   CLAY_APP_NAME - The name of the application. This will be used
#                   as the project name and the executable name.
#
# Options (to be passed with ARGN):
#   VERSION     - Specify the version of the application.
#   SOURCES     - List of source files for the application.
#   CUSTOM_MAIN - Path to custom main.cpp (if not provided, one is generated).
#   LINK_LIBS   - List of libraries to link agains, if Qt depedencies
#                 are listed no corresponding find_package is need
#                 the macro takes care about it.
#   QML_FILES   - List of QML files to be included in the application.
#   RES_FILES   - List of resource files like images and sounds.
#   IOS_DIR     - Custom directory for iOS-specific files.
#   ANDROID_DIR - Custom directory for Android-specific files, laid over the
#                 Qt kit's template: AndroidManifest.xml, res/ ... An app that
#                 gives one brings its own manifest and icon.
#   APP_ID      - The app's id on Android, org.clayground.<name> by default. A
#                 store ties an app to its id for good.
#   APP_NAME    - The name people see on Android, in the app library for
#                 example; <name> by default.
#   ANDROID_PERMISSIONS - What the app may do on Android beyond the network,
#                 by the names without "android.permission.":
#                 CHANGE_WIFI_MULTICAST_STATE for LanRooms, for example. Not
#                 with ANDROID_DIR, whose manifest is the app's own.
#   MICROPHONE  - The app may ask for the microphone, for SpeechRecorder of
#                 Clayground.Sound: a sentence that says what for. macOS shows
#                 it in its question. On Android the app may then ask; not with
#                 ANDROID_DIR, whose manifest is the app's own. Nothing is
#                 recorded, and nobody asked, until the app starts to.
#   QUEST       - Builds the Android app for Meta's Quest headsets: their VR
#                 manifest, target level 34. Does nothing on other platforms.
#                 tools/quest-run/quest-run <name> then builds it, installs it
#                 on the headset, starts it and shows its log;
#                 tools/quest-run/quest-upload <name> brings it to testers.
#   DEVELOPMENT - The app is a tool for whoever develops with it and must not
#                 reach anyone else: quest-upload refuses it.
#
# On Android the package carries the licence texts of Qt and of the libraries
# the plugins build into it, in assets/licenses; making it needs Python 3. A
# Windows package has them with clay_app_package(... LICENSES). A plugin that
# brings a library adds
# "<name>|<file>" to the global property CLAY_LICENSE_TEXTS. An app with an
# ANDROID_DIR of its own packs them itself.
#
# CLAY_QUEST_VERSION_CODE, a cache variable, is the version code of the QUEST
# apps; a release channel refuses one it has had. quest-upload sets it, and so
# does quest-run --for, with CLAY_QUEST_VERSION_NAME in place of VERSION: the
# version and commit that Android shows for the app (#788).
#
# Requirements:
#   Qt6 with components Core, Qml, and Quick.
#
# Example usage:
#   clay_app(MyApp
#       VERSION "1.0.0"
#       SOURCES main.cpp MyApp.cpp
#       LINK_LIBS MyLib
#       QML_FILES main.qml Component.qml
#       RES_FILES some_image.jpg
#       IOS_DIR "./ios"
#       ANDROID_DIR "./android"
#   )
#   On Android the package is built with the target <name>_make_apk.
#
# Notes:
#   - This macro configures a Qt executable with the given parameters and handles platform-specific adjustments.
#   - IOS and ANDROID blocks handle specific customizations for those platforms.
#   - The macro sets up a test target for non-mobile platforms.
##
macro(clay_app CLAY_APP_NAME)

    cmake_minimum_required(VERSION ${CLAY_CMAKE_MIN_VERSION})

    # Argument Parsing
    set (_clay_app_options QUEST DEVELOPMENT)
    set (oneValueArgs STYLE VERSION CUSTOM_MAIN APP_ID APP_NAME MICROPHONE)
    set (multiValueArgs
            SOURCES
            LINK_LIBS
            QML_FILES
            RES_FILES
            IOS_DIR
            ANDROID_DIR
            ANDROID_PERMISSIONS
        )
    cmake_parse_arguments(CLAY_APP
                            "${_clay_app_options}"
                            "${oneValueArgs}"
                            "${multiValueArgs}"
                            ${ARGN})

    # A session runs what somebody else's computer sends (#743). That is for
    # people who develop together, never in an app that is handed out: quest-upload
    # refuses whatever is marked DEVELOPMENT.
    if("claysession" IN_LIST CLAY_APP_LINK_LIBS AND NOT CLAY_APP_DEVELOPMENT)
        message(FATAL_ERROR "clay_app: ${CLAY_APP_NAME} links claysession, so it could join a "
                            "session and run somebody else's code. Only an app marked "
                            "DEVELOPMENT may.")
    endif()

    project (${CLAY_APP_NAME} VERSION ${CLAY_APP_VERSION})

    set(CMAKE_INCLUDE_CURRENT_DIR ON)
    set(CMAKE_AUTOUIC ON)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    # Extract Qt libraries from LINK_LIBS
    # Letting the user provide the Qt:: prefix also allows the Qt Creator to
    # offer jump to for the depdendency.
    set(QT_LIB_PREFIX "Qt::")
    set(CLAY_APP_QT_LIBS "")
    foreach(lib ${CLAY_APP_LINK_LIBS})
        if(lib MATCHES "^${QT_LIB_PREFIX}")
            string(REPLACE "${QT_LIB_PREFIX}" "" qt_lib ${lib})
            list(APPEND CLAY_APP_QT_LIBS ${qt_lib})
        endif()
    endforeach()

    # Find the necessary Qt packages
    foreach(QT_LIB ${CLAY_APP_QT_LIBS})
        find_package(Qt6 COMPONENTS ${QT_LIB} REQUIRED)
    endforeach()

    set(CLAY_APP_TEMPLATE_DIR ${CLAY_CMAKE_SCRIPT_DIR}/clay_app)
    set(CLAYGROUND_IMPORT_PLUGINS $CACHE{CLAYGROUND_IMPORT_PLUGINS})
    string(REPLACE " Q_IMPORT" "\nQ_IMPORT" CLAYGROUND_IMPORT_PLUGINS "${CLAYGROUND_IMPORT_PLUGINS}")

    # Generate the app configuration header (contains static plugin imports, etc.)
    set(CLAY_APP_CFG_DIR ${CMAKE_CURRENT_BINARY_DIR}/clayground)
    file(MAKE_DIRECTORY ${CLAY_APP_CFG_DIR})
    configure_file(${CLAY_APP_TEMPLATE_DIR}/clayground_app_cfg.h.in
                   ${CLAY_APP_CFG_DIR}/clayground_app_cfg.h)

    # Determine main.cpp source (custom or generated)
    if(CLAY_APP_CUSTOM_MAIN)
        set(CLAY_APP_MAIN_CPP ${CLAY_APP_CUSTOM_MAIN})
    else()
        # Generate main.cpp from template
        if(CLAY_APP_STYLE)
            if(NOT "QuickControls2" IN_LIST CLAY_APP_QT_LIBS)
                message(FATAL_ERROR "App ${CLAY_APP_NAME} uses custom style -> Qt::QuickControls2 is needed as dependency")
            endif()
            set(CLAY_APP_STYLE_INCLUDE "#include <QQuickStyle>")
            set(CLAY_APP_SET_STYLE_IF_NOT_AUTO "QQuickStyle::setStyle(\"${CLAY_APP_STYLE}\");")
        else()
            set(CLAY_APP_SET_STYLE_IF_NOT_AUTO "// Uses auto-mode -> chose style based on target platform.")
        endif()
        set(CLAY_APP_NAME ${CLAY_APP_NAME})
        configure_file(${CLAY_APP_TEMPLATE_DIR}/main.cpp.in main.cpp)
        set(CLAY_APP_MAIN_CPP ${CMAKE_CURRENT_BINARY_DIR}/main.cpp)
    endif()

    qt_add_executable(${PROJECT_NAME} WIN32
        ${CLAY_APP_MAIN_CPP}
        ${CLAY_APP_TEMPLATE_DIR}/clayground_verify.cpp
        ${CLAY_APP_SOURCES} )

    # Add include path for generated clayground_app_cfg.h
    target_include_directories(${PROJECT_NAME} PRIVATE ${CLAY_APP_CFG_DIR})

    # Where the app's QML sources live: the QML is compiled into the
    # executable, so a deploy tool scanning for what the app imports needs
    # the source directories (clay_app_package).
    set(_clay_app_qml_dirs "")
    foreach(_clay_app_qml ${CLAY_APP_QML_FILES})
        get_filename_component(_clay_app_qml_dir "${_clay_app_qml}" ABSOLUTE
                               BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        get_filename_component(_clay_app_qml_dir "${_clay_app_qml_dir}" DIRECTORY)
        list(APPEND _clay_app_qml_dirs "${_clay_app_qml_dir}")
    endforeach()
    list(REMOVE_DUPLICATES _clay_app_qml_dirs)
    set_target_properties(${PROJECT_NAME} PROPERTIES CLAY_APP_QML_DIRS "${_clay_app_qml_dirs}")

    if(APPLE)
        # Adds FFMPEG dylibs to the app package, this
        # works for dev builds but the results get refused by the app store
        # Unfortunately there is no workaround at the moment, but there is
        # an open issue (+ potential patch) that needs to be fixed (see QTBUG-130813)
        # To be re-checked as soon as a Qt version (6.8.1!?) with the fix has been
        # released.
        qt_add_ios_ffmpeg_libraries(${PROJECT_NAME})
        set_target_properties(${PROJECT_NAME} PROPERTIES MACOSX_BUNDLE TRUE)
        if(CLAY_APP_MICROPHONE)
            clay_allow_microphone(${PROJECT_NAME} "${CLAY_APP_MICROPHONE}")
        endif()
    endif()

    target_compile_definitions(${PROJECT_NAME}
        PRIVATE
            $<$<OR:$<CONFIG:Debug>,$<CONFIG:RelWithDebInfo>>:QT_QML_DEBUG>
            $<$<STREQUAL:"${CLAYPLUGIN_LINKING}","STATIC">:CLAYPLUGIN_LINKING_STATIC>
    )
    target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
    # Qt Lists
    foreach(QT_LIB ${CLAY_APP_QT_LIBS})
        target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::${QT_LIB})
    endforeach()
    # Custom Libs and static plugin libs
    # (needed when plugins need to be linked
    #  statically e.g. for iOS)
    target_link_libraries(${PROJECT_NAME}
        PRIVATE
            ${CLAY_APP_LINK_LIBS}
            $CACHE{CLAYGROUND_STATIC_PLUGINS})

    qt6_policy(SET QTP0001 NEW)
    qt_add_qml_module(${PROJECT_NAME}
        URI ${PROJECT_NAME}
        RESOURCE_PREFIX /
        NO_RESOURCE_TARGET_PATH
        VERSION   ${CLAY_APP_VERSION}
        QML_FILES ${CLAY_APP_QML_FILES}
        RESOURCES ${CLAY_APP_RES_FILES}
    )

    if (IOS)

        if(NOT DEFINED CLAY_APP_IOS_DIR)
            set(CLAY_APP_IOS_DIR "${CLAY_APP_TEMPLATE_DIR}/ios")
        endif()

        message("clay_app: Target platform iOS with ios dir: ${CLAY_APP_IOS_DIR}")

        # App Metadata (Version, Permissions ...)
        set(info_plist_path "${CLAY_APP_IOS_DIR}/Info.plist")
        if(EXISTS "${info_plist_path}")
            message(STATUS "Using custom Info.plist ${info_plist_path}")
            set_target_properties(${PROJECT_NAME} PROPERTIES
               MACOSX_BUNDLE_INFO_PLIST "${info_plist_path}")
        else()
            message(STATUS "No Info.plist.in present, using default one provided by CMake.")
        endif()

        # Assets like app icon
        set(asset_catalog_path "${CLAY_APP_IOS_DIR}/Assets.xcassets")
        target_sources(${PROJECT_NAME} PRIVATE "${asset_catalog_path}")
        set_source_files_properties(${asset_catalog_path} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        set_target_properties(${PROJECT_NAME}
            PROPERTIES XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)

        # Translations
        set(LOCALIZATION_ROOT "${CLAY_APP_IOS_DIR}")
        file(GLOB LOCALIZATION_DIRS "${LOCALIZATION_ROOT}/*.lproj")
        foreach(LPROJ_DIR IN LISTS LOCALIZATION_DIRS)
            # Get the name of the .lproj directory (e.g., en.lproj)
            get_filename_component(LPROJ_NAME "${LPROJ_DIR}" NAME)
            # Find all files within the .lproj directory
            file(GLOB LOCALIZATION_FILES "${LPROJ_DIR}/*")
            # Add each file to the project sources and specify its package location
            foreach(LOCALIZATION_FILE IN LISTS LOCALIZATION_FILES)
                get_filename_component(FILE_NAME "${LOCALIZATION_FILE}" NAME)
                message(STATUS "Adding localization file: ${FILE_NAME} in ${LPROJ_NAME}")
                # Add the file to your project's sources
                target_sources(${PROJECT_NAME} PRIVATE "${LOCALIZATION_FILE}")
                # Set the property to ensure it's placed in the correct resource directory
                set_source_files_properties("${LOCALIZATION_FILE}" PROPERTIES
                                            MACOSX_PACKAGE_LOCATION "Resources/${LPROJ_NAME}")
            endforeach()
        endforeach()

    elseif(ANDROID)

        if(CLAY_APP_MICROPHONE)
            list(APPEND CLAY_APP_ANDROID_PERMISSIONS RECORD_AUDIO)
        endif()

        # The Gradle files and, for an ordinary app, the manifest come from
        # the Qt kit the app is built with: a copy kept here went stale with
        # the first Qt that changed its own (#672). What a package source
        # directory holds is laid over the kit's.
        if(CLAY_APP_ANDROID_DIR)
            get_filename_component(_clay_app_android_dir "${CLAY_APP_ANDROID_DIR}" ABSOLUTE
                                   BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        else()
            set(_clay_app_android_dir "${CMAKE_CURRENT_BINARY_DIR}/android")
            file(COPY "${CLAY_APP_TEMPLATE_DIR}/android/res"
                 DESTINATION "${_clay_app_android_dir}")
            if(CLAY_APP_QUEST)
                # The permissions go in here: the list is written by hand, as
                # the template says why
                set(_clay_app_permissions "")
                foreach(_permission IN LISTS CLAY_APP_ANDROID_PERMISSIONS)
                    string(APPEND _clay_app_permissions
                           "\n    <uses-permission android:name=\"android.permission.${_permission}\"/>")
                endforeach()
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                             "${CLAY_APP_TEMPLATE_DIR}/quest/AndroidManifest.xml")
                file(READ "${CLAY_APP_TEMPLATE_DIR}/quest/AndroidManifest.xml" _clay_app_manifest)
                string(REPLACE "<!-- APP PERMISSIONS -->" "${_clay_app_permissions}"
                       _clay_app_manifest "${_clay_app_manifest}")
                file(CONFIGURE OUTPUT "${_clay_app_android_dir}/AndroidManifest.xml"
                     CONTENT "@_clay_app_manifest@" @ONLY)
                configure_file("${CLAY_APP_TEMPLATE_DIR}/quest/res/xml/network_security_config.xml"
                               "${_clay_app_android_dir}/res/xml/network_security_config.xml" COPYONLY)
            else()
                file(REMOVE "${_clay_app_android_dir}/AndroidManifest.xml")
                foreach(_permission IN LISTS CLAY_APP_ANDROID_PERMISSIONS)
                    qt_add_android_permission(${PROJECT_NAME}
                                              NAME "android.permission.${_permission}")
                endforeach()
            endif()
            set_target_properties(${PROJECT_NAME} PROPERTIES
                QT_ANDROID_APP_ICON "@drawable/icon")

            # Whoever gets the package gets the terms of what is in it, Qt's
            # and those of every library a plugin builds in: Apache-2.0, for
            # one, asks for that (#702, #731). Before the package is made, as
            # Qt's tool then takes them from the package's source directory.
            get_property(_clay_app_texts GLOBAL PROPERTY CLAY_LICENSE_TEXTS)
            set(_clay_app_licenses "${CLAY_APP_TEMPLATE_DIR}/licenses.py")
            set(_clay_app_sbom "${QT6_INSTALL_PREFIX}/sbom")
            set(_clay_app_text_args "")
            set(_clay_app_text_files "")
            foreach(_text IN LISTS _clay_app_texts)
                list(APPEND _clay_app_text_args --text "${_text}")
                string(REGEX REPLACE "^[^|]+[|]" "" _text "${_text}")
                list(APPEND _clay_app_text_files "${_text}")
            endforeach()
            # Not REQUIRED: configuring needs no Python, making the package does
            find_package(Python3 COMPONENTS Interpreter)
            if(Python3_Interpreter_FOUND)
                set(_clay_app_licenses_command "${Python3_EXECUTABLE}" "${_clay_app_licenses}"
                    --android "${_clay_app_android_dir}/assets/licenses"
                    --qt-sbom "${_clay_app_sbom}" ${_clay_app_text_args})
            else()
                set(_clay_app_licenses_command ${CMAKE_COMMAND} -E echo
                    "clay_app: the licence texts need Python 3, and configure found none - install it and configure again"
                    COMMAND ${CMAKE_COMMAND} -E false)
            endif()
            file(GLOB _clay_app_parts "${_clay_app_sbom}/*.spdx.json" "${CLAY_APP_TEMPLATE_DIR}/licenses/*.txt")
            add_custom_command(OUTPUT "${_clay_app_android_dir}/assets/licenses/README.txt"
                COMMAND ${_clay_app_licenses_command}
                DEPENDS "${_clay_app_licenses}" ${_clay_app_parts} ${_clay_app_text_files}
                COMMENT "Collecting the licence texts of ${PROJECT_NAME}"
                VERBATIM)
            add_custom_target(${PROJECT_NAME}_licenses
                DEPENDS "${_clay_app_android_dir}/assets/licenses/README.txt")
            add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_licenses)
        endif()

        if(CLAY_APP_APP_ID)
            set(_clay_app_id "${CLAY_APP_APP_ID}")
        else()
            # A Java package name has no hyphens
            string(REPLACE "-" "_" _clay_app_id "org.clayground.${PROJECT_NAME}")
        endif()

        if(CLAY_APP_APP_NAME)
            set(_clay_app_label "${CLAY_APP_APP_NAME}")
        else()
            set(_clay_app_label "${PROJECT_NAME}")
        endif()

        set_target_properties(${PROJECT_NAME} PROPERTIES
            QT_ANDROID_PACKAGE_SOURCE_DIR "${_clay_app_android_dir}"
            QT_ANDROID_PACKAGE_NAME "${_clay_app_id}"
            QT_ANDROID_APP_NAME "${_clay_app_label}")
        if(CLAY_APP_VERSION)
            set_target_properties(${PROJECT_NAME} PROPERTIES
                QT_ANDROID_VERSION_NAME "${CLAY_APP_VERSION}")
        endif()

        # Clayground.Storage opens SQLite through a driver plugin of Qt Sql
        # that is loaded by name at run time. A package carries only the
        # plugins of the Qt modules the app itself links, so without this
        # nothing could be stored on the device (#673).
        find_package(Qt6 REQUIRED COMPONENTS Sql)
        target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Sql)
        # The same holds for what plays a sound file, Music, SpeechPlayer and a
        # character's speech: Qt Multimedia finds it by name at run time (#760).
        find_package(Qt6 REQUIRED COMPONENTS Multimedia)
        target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Multimedia)

        if(CLAY_APP_QUEST)
            # Meta's store asks for target level 34 and recommends 32 as the
            # lowest; Qt's own default of 36 is newer than the headset.
            set_target_properties(${PROJECT_NAME} PROPERTIES
                QT_ANDROID_TARGET_SDK_VERSION 34
                QT_ANDROID_MIN_SDK_VERSION 32)
            if(CLAY_QUEST_VERSION_CODE)
                set_target_properties(${PROJECT_NAME} PROPERTIES
                    QT_ANDROID_VERSION_CODE "${CLAY_QUEST_VERSION_CODE}")
            endif()
            if(CLAY_QUEST_VERSION_NAME)
                set_target_properties(${PROJECT_NAME} PROPERTIES
                    QT_ANDROID_VERSION_NAME "${CLAY_QUEST_VERSION_NAME}")
            endif()
            if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
                message(WARNING "clay_app: ${PROJECT_NAME} is a QUEST app, and a Quest runs "
                                "arm64-v8a only, not ${ANDROID_ABI}")
            endif()

            # What tools/quest-run needs to build, install and start the app
            # (#699). The folder and the file name are androiddeployqt's.
            if(QT_USE_TARGET_ANDROID_BUILD_DIR)
                set(_clay_app_apk_dir "${CMAKE_CURRENT_BINARY_DIR}/android-build-${PROJECT_NAME}")
            else()
                set(_clay_app_apk_dir "${CMAKE_CURRENT_BINARY_DIR}/android-build")
            endif()
            set(_clay_app_development false)
            if(CLAY_APP_DEVELOPMENT)
                set(_clay_app_development true)
            endif()
            file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/quest-apps/${PROJECT_NAME}.json" CONTENT
"{
  \"name\": \"${PROJECT_NAME}\",
  \"id\": \"${_clay_app_id}\",
  \"version\": \"${CLAY_APP_VERSION}\",
  \"development\": ${_clay_app_development},
  \"target\": \"${PROJECT_NAME}_make_apk\",
  \"apk\": \"${_clay_app_apk_dir}/${PROJECT_NAME}.apk\"
}
")
        endif()

    elseif(EMSCRIPTEN)

        message(STATUS "clay_app: Target platform WebAssembly (Emscripten)")

        # WASM-specific target properties
        # Initial memory allocation (can be overridden per-app)
        set_target_properties(${PROJECT_NAME} PROPERTIES
            QT_WASM_INITIAL_MEMORY "64MB"
        )

        # Optimization for release builds
        if(CMAKE_BUILD_TYPE STREQUAL "Release")
            target_compile_options(${PROJECT_NAME} PRIVATE -Os)
            target_link_options(${PROJECT_NAME} PRIVATE -Os)
        endif()

    else() # Desktop targets

        # Integrate the QML plugins in the package.
        #
        # The copy below takes bin/qml wholesale, and bin/qml is written by the
        # QML modules of every plugin. Without this edge those modules and this
        # app build in parallel, so a first build in a clean tree copies a
        # half-filled directory and the app comes up without its plugins (#188).
        if(TARGET clay_qml_modules)
            add_dependencies(${PROJECT_NAME} clay_qml_modules)
        endif()

        if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            add_custom_command(
                TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/qml"
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${PROJECT_NAME}.app/Contents/Resources/qml"
            )
        endif()

        add_test(NAME test${PROJECT_NAME} COMMAND ${PROJECT_NAME})
        set_tests_properties(test${PROJECT_NAME} PROPERTIES
            ENVIRONMENT "QSG_INFO=1;QT_OPENGL=software;QT_QPA_PLATFORM=minimal")

    endif()

    qt_import_qml_plugins(${PROJECT_NAME})
endmacro()

# clay_app_package(): an opt-in package target for an app built with clay_app
include(clayapppackage)
# MICROPHONE
include(claymicrophone)
