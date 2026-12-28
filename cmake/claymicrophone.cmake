# (c) Clayground Contributors - MIT License, see "LICENSE" file

##
# `clay_allow_microphone(<target> "<why>")` lets a program on a Mac ask for the
#  microphone. macOS shows <why> in its question, and a program without such a
#  text is refused without one. clay_app() calls it for an app with MICROPHONE;
#  a program without a bundle, as the dojo, calls it itself.
#
#  Does nothing on other platforms.
##
function(clay_allow_microphone TARGET WHY)
    if(NOT APPLE OR IOS)
        return()
    endif()
    string(REPLACE "&" "&amp;" _why "${WHY}")
    string(REPLACE "<" "&lt;" _why "${_why}")

    set(_plist "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}-microphone/Info.plist")
    get_target_property(_bundle ${TARGET} MACOSX_BUNDLE)
    if(_bundle)
        # Qt's own list with the text added; CMake fills in the rest of it
        set(_template "${QT_CMAKE_ROOT}/macos/Info.plist.app.in")
        if(NOT EXISTS "${_template}")
            set(_template "${Qt6_DIR}/macos/Info.plist.app.in")
        endif()
        file(READ "${_template}" _content)
        string(REGEX REPLACE "</dict>[ \t\r\n]*</plist>"
               "\t<key>NSMicrophoneUsageDescription</key>\n\t<string>${_why}</string>\n</dict>\n</plist>"
               _content "${_content}")
        file(CONFIGURE OUTPUT "${_plist}" CONTENT "@_content@" @ONLY)
        # Qt's own step at the end of the configure reads it and links its
        # plugin that asks
        set_target_properties(${TARGET} PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${_plist}")
        return()
    endif()

    # A plain program carries the list inside itself
    file(CONFIGURE OUTPUT "${_plist}" CONTENT
"<?xml version=\"1.0\" encoding=\"UTF-8\"?>
<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">
<plist version=\"1.0\">
<dict>
\t<key>CFBundleIdentifier</key>
\t<string>org.clayground.${TARGET}</string>
\t<key>CFBundleName</key>
\t<string>${TARGET}</string>
\t<key>NSMicrophoneUsageDescription</key>
\t<string>@_why@</string>
</dict>
</plist>
" @ONLY)
    target_link_options(${TARGET} PRIVATE "SHELL:-Wl,-sectcreate,__TEXT,__info_plist,${_plist}")
    set_property(TARGET ${TARGET} APPEND PROPERTY LINK_DEPENDS "${_plist}")
    if(TARGET Qt6::QDarwinMicrophonePermissionPlugin)
        # What Qt does by itself for an app with a bundle
        set_target_properties(${TARGET} PROPERTIES
            _qt_has_QDarwinMicrophonePermissionPlugin_usage_description TRUE)
        qt6_import_plugins(${TARGET} INCLUDE Qt6::QDarwinMicrophonePermissionPlugin)
    endif()
endfunction()
