# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Cad links no Qt Quick 3D (#664): the GPL module stays out of an
# app that only reads a CAD file. Run as
#   cmake -DLINKS=<file> -P check_links.cmake
# where <file>, written by file(GENERATE), sets READER_<target> to what each
# target of the reader links, and VIEW to what Clayground.Cad3d links.
#
# A reader target may link Qt Core, Gui and Qml, and the reader's own targets
# - nothing of Qt Quick, and no other Clayground target, which could bring Qt
# Quick 3D in behind it. The view must link Qt Quick 3D: otherwise this check
# could not tell a name it sees from one it does not.

include("${LINKS}")

set(failures "")
foreach(target ClayCadModel ClayCad ClayCadplugin)
    foreach(lib IN LISTS READER_${target})
        if(lib MATCHES "Quick")
            string(APPEND failures "\n  ${target} links ${lib}")
        elseif(lib MATCHES "^Clay" AND NOT lib MATCHES "^(ClayCadModel|ClayCad|Clayground::CadModel)$")
            string(APPEND failures "\n  ${target} links ${lib}, another Clayground target")
        endif()
    endforeach()
    message(STATUS "${target}: ${READER_${target}}")
endforeach()

if(NOT VIEW MATCHES "Quick3D")
    string(APPEND failures "\n  ClayCad3d does not seem to link Qt Quick 3D (${VIEW}) - "
                           "the check cannot see what a target links")
endif()
message(STATUS "ClayCad3d: ${VIEW}")

if(failures)
    message(FATAL_ERROR "Clayground.Cad must link no Qt Quick 3D:${failures}")
endif()
