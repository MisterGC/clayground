# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Packages an app built with clay_app for a machine without Qt. Run by the
# <app>_package target that clay_app_package() defines, which passes:
#   PLATFORM   macos | windows | linux
#   APP, EXE   the app's target name and executable; BUNDLE its .app (macOS),
#              empty for a program without one, whose package is a folder
#   NAME, FILE_NAME, ARCH, ICON, OUT_DIR   see clay_app_package()
#   QML_DIR    the build's bin/qml, every Clayground QML module
#   BIN_DIR, LIB_DIR   where the build put executables and libraries
#   SCAN_DIRS  directories with QML the deploy tool scans for imports (|-separated)
#   SEARCH_DIRS  more directories with libraries the app links (|-separated)
#   TOOL       macdeployqt, windeployqt, or qmake (Linux)
#   QT_BINS, QT_LIBS, QT_PLUGINS   the Qt the app is built with
#   LINUXDEPLOY  linuxdeploy, if not on PATH
# and for a package that is a folder, on Windows and macOS, each |-separated:
#   PROGRAMS   more executables of the build; QT_TOOLS names of Qt's
#   WITHOUT    modules that stay out, by their target's name
#   FILES      files for the package's folder
#   LICENSES   whether the package gets its licence texts, from LICENSE_TEXTS,
#              "<name>=<file>" of the libraries built in, and QT_SBOM, Qt's
#              parts lists; PYTHON is the interpreter for licenses.py
#
# The deploy tools leave gaps a player's machine shows at once; each repair
# below names the gap it closes. They were found by starting packages on
# machines without Qt (MisterGC/shapes-and-stone#41).

cmake_minimum_required(VERSION 3.20)

string(REPLACE "|" ";" SCAN_DIRS "${SCAN_DIRS}")
string(REPLACE "|" ";" SEARCH_DIRS "${SEARCH_DIRS}")
foreach(list PROGRAMS QT_TOOLS WITHOUT FILES LICENSE_TEXTS)
    string(REPLACE "|" ";" ${list} "${${list}}")
endforeach()
file(MAKE_DIRECTORY "${OUT_DIR}")

function(_clay_run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result)
    if(NOT _result EQUAL 0)
        list(JOIN ARGN " " _cmd)
        message(FATAL_ERROR "clay_app_package: failed (${_result}): ${_cmd}")
    endif()
endfunction()

# Qt's SQL drivers other than SQLite link client libraries (PostgreSQL,
# MySQL, ODBC ...) a player does not have. Clayground.Storage needs SQLite.
function(_clay_drop_sql_drivers dir keep)
    file(GLOB _drivers "${dir}/*")
    foreach(_d ${_drivers})
        get_filename_component(_n "${_d}" NAME)
        if(NOT _n STREQUAL keep)
            file(REMOVE "${_d}")
        endif()
    endforeach()
endfunction()

# Modules of examples lie among Clayground's in bin/qml: removes those of
# WITHOUT from <dir>. The library that loads a module is called
# "<target>plugin", after the module's target.
function(_clay_leave_out dir prefix suffix)
    foreach(m ${WITHOUT})
        file(GLOB_RECURSE plugins "${dir}/${prefix}${m}plugin${suffix}")
        foreach(p ${plugins})
            get_filename_component(d "${p}" DIRECTORY)
            message(STATUS "clay_app_package: leaving out ${d}")
            file(REMOVE_RECURSE "${d}")
        endforeach()
    endforeach()
endfunction()

# The licence texts of everything in <pkg>, by licenses.py. <own>: the programs
# of the build that are in it
function(_clay_licenses pkg own)
    set(args --package "${pkg}" --system ${PLATFORM} --qt-sbom "${QT_SBOM}")
    foreach(e ${own})
        get_filename_component(n "${e}" NAME)
        list(APPEND args --app "${n}")
    endforeach()
    foreach(t ${LICENSE_TEXTS})
        string(REPLACE "=" "|" t "${t}")
        list(APPEND args --text "${t}")
    endforeach()
    _clay_run("${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/licenses.py" ${args})
endfunction()

# What a Mach-O file links, its own name (LC_ID_DYLIB) left out
function(_clay_links file result)
    execute_process(COMMAND otool -L "${file}" OUTPUT_VARIABLE out)
    execute_process(COMMAND otool -D "${file}" OUTPUT_VARIABLE id)
    string(REPLACE "\n" ";" id "${id}")
    string(REPLACE "\n" ";" lines "${out}")
    set(deps "")
    foreach(l ${lines})
        # "<file>:" or "<file> (architecture arm64):" heads each listing
        if(l MATCHES ":$")
            continue()
        endif()
        string(STRIP "${l}" l)
        string(REGEX REPLACE " \\(compatibility.*$" "" dep "${l}")
        if(NOT dep STREQUAL "" AND NOT dep IN_LIST id)
            list(APPEND deps "${dep}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES deps)
    set(${result} "${deps}" PARENT_SCOPE)
endfunction()

# Where a Mach-O file searches. A universal one says it once per architecture;
# install_name_tool changes all of them at once
function(_clay_rpaths file result)
    execute_process(COMMAND otool -l "${file}" OUTPUT_VARIABLE out)
    string(REGEX MATCHALL "cmd LC_RPATH\n[^\n]*\n *path [^\n]*" found "${out}")
    set(rpaths "")
    foreach(r ${found})
        string(REGEX REPLACE "^.*\n *path (.*) \\(offset [0-9]+\\)$" "\\1" r "${r}")
        list(APPEND rpaths "${r}")
    endforeach()
    list(REMOVE_DUPLICATES rpaths)
    set(${result} "${rpaths}" PARENT_SCOPE)
endfunction()

# Before the work, not after it
if(LICENSES AND NOT PYTHON)
    message(FATAL_ERROR "clay_app_package: the licence texts need Python 3, and configure "
        "found none - install it and configure again")
endif()

# ---------------------------------------------------------------- macOS
if(PLATFORM STREQUAL "macos")

    set(zip "${OUT_DIR}/${FILE_NAME}-macos-${ARCH}.zip")
    file(REMOVE "${zip}")
    if(BUNDLE)
        set(app "${OUT_DIR}/${NAME}.app")
        set(root "${app}")
        file(REMOVE_RECURSE "${app}")
        _clay_run(ditto "${BUNDLE}" "${app}")
    else()
        # macdeployqt works on app bundles only, so the programs lie in one
        # until it is done; then all of it moves into the folder (below)
        set(app "${OUT_DIR}/deploy/${NAME}.app")
        set(root "${OUT_DIR}/${NAME}")
        file(REMOVE_RECURSE "${OUT_DIR}/deploy" "${root}")
        set(programs "")
        foreach(t ${QT_TOOLS})
            list(APPEND programs "${QT_BINS}/${t}")
        endforeach()
        file(COPY ${EXE} ${PROGRAMS} ${programs} DESTINATION "${app}/Contents/MacOS")
        get_filename_component(first "${EXE}" NAME)
        file(WRITE "${app}/Contents/Info.plist"
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
            "<key>CFBundleExecutable</key><string>${first}</string></dict></plist>\n")
    endif()

    # clay_app copies bin/qml into the bundle only when the app links, so a
    # plugin rebuilt since then would ship as it was. Copied again from the
    # finished build.
    file(REMOVE_RECURSE "${app}/Contents/Resources/qml")
    _clay_run(ditto "${QML_DIR}" "${app}/Contents/Resources/qml")
    _clay_leave_out("${app}/Contents/Resources/qml" lib .dylib)

    set(args "${app}" "-qmlimport=${QML_DIR}" -verbose=1)
    if(NOT BUNDLE)
        # The other programs by name, or the Qt that only they link stays out.
        # Signed is everything below, once it lies where it stays
        list(APPEND args -no-codesign)
        file(GLOB others "${app}/Contents/MacOS/*")
        foreach(f ${others})
            list(APPEND args "-executable=${f}")
        endforeach()
    endif()
    foreach(d ${SCAN_DIRS})
        list(APPEND args "-qmldir=${d}")
    endforeach()
    _clay_run("${TOOL}" ${args})

    _clay_drop_sql_drivers("${app}/Contents/PlugIns/sqldrivers" libqsqlite.dylib)

    # Qt's headless platform, so the app's start check (QT_QPA_PLATFORM=
    # minimal) runs on the package too; macdeployqt takes only cocoa along.
    file(COPY "${QT_PLUGINS}/platforms/libqminimal.dylib"
         DESTINATION "${app}/Contents/PlugIns/platforms")

    # What RuntimeLoader reads a 3D model with (#808). macdeployqt brings the
    # module it is in but not this plugin of it, which windeployqt does bring
    if(EXISTS "${app}/Contents/Frameworks/QtQuick3DAssetUtils.framework"
            AND EXISTS "${QT_PLUGINS}/assetimporters/libassimp.dylib")
        file(COPY "${QT_PLUGINS}/assetimporters/libassimp.dylib"
             DESTINATION "${app}/Contents/PlugIns/assetimporters")
    endif()

    # A folder has the programs at its top, as on Windows, and beside them what
    # a bundle has in Contents
    if(NOT BUNDLE)
        # The one that draws without a screen, for a program run by another
        file(COPY "${QT_PLUGINS}/platforms/libqoffscreen.dylib"
             DESTINATION "${app}/Contents/PlugIns/platforms")
        # macdeployqt links the QML modules' libraries to PlugIns/quick, which
        # is somewhere else from now on: each back to its module
        file(GLOB_RECURSE links "${app}/Contents/Resources/qml/*.dylib")
        foreach(l ${links})
            if(IS_SYMLINK "${l}")
                file(REAL_PATH "${l}" target)
                file(REMOVE "${l}")
                file(RENAME "${target}" "${l}")
            endif()
        endforeach()
        file(REMOVE_RECURSE "${app}/Contents/PlugIns/quick")
        file(RENAME "${app}/Contents/MacOS" "${root}")
        file(RENAME "${app}/Contents/Resources/qml" "${root}/qml")
        file(RENAME "${app}/Contents/Frameworks" "${root}/Frameworks")
        file(RENAME "${app}/Contents/PlugIns" "${root}/plugins")
        file(REMOVE_RECURSE "${OUT_DIR}/deploy")
        file(WRITE "${root}/qt.conf" "[Paths]\nPrefix = .\nPlugins = plugins\nQmlImports = qml\n")
    endif()

    # Every Mach-O file in the package
    file(GLOB_RECURSE files LIST_DIRECTORIES false "${root}/*")
    set(machos "")
    foreach(f ${files})
        if(IS_SYMLINK "${f}")
            continue()
        endif()
        file(READ "${f}" magic LIMIT 4 HEX)
        if(magic MATCHES "^(cffaedfe|cefaedfe|cafebabe)$")
            list(APPEND machos "${f}")
        endif()
    endforeach()

    # Clayground's libraries keep the build's rpaths, into the Qt kit and the
    # build tree: on the build machine they would load Qt from outside the
    # package. The executable's @executable_path/../Frameworks is all they need.
    # In a folder no such path of a bundle fits any more: there every library is
    # looked up through @rpath, and the programs say where that is.
    foreach(f ${machos})
        set(edits "")
        _clay_rpaths("${f}" rpaths)
        foreach(r ${rpaths})
            if(NOT BUNDLE OR NOT r MATCHES "^@")
                list(APPEND edits -delete_rpath "${r}")
            endif()
        endforeach()
        if(NOT BUNDLE)
            _clay_links("${f}" deps)
            foreach(dep ${deps})
                if(dep MATCHES "^@(executable|loader)_path/(\\.\\./)+Frameworks/(.*)$")
                    list(APPEND edits -change "${dep}" "@rpath/${CMAKE_MATCH_3}")
                endif()
            endforeach()
            get_filename_component(d "${f}" DIRECTORY)
            if(d STREQUAL root)
                list(APPEND edits -add_rpath "@executable_path/Frameworks")
            endif()
        endif()
        if(edits)
            _clay_run(install_name_tool ${edits} "${f}")
        endif()
    endforeach()

    # A changed binary loses its signature, and Apple Silicon starts nothing
    # unsigned. Signed ad hoc: without an Apple developer id Gatekeeper asks
    # the player once.
    if(BUNDLE)
        _clay_run(codesign --force --deep --sign - "${app}")
    else()
        # A folder has no signature of its own. First what is loaded, a
        # framework as a whole, then the programs
        file(GLOB frameworks "${root}/Frameworks/*.framework")
        set(libraries ${machos})
        list(FILTER libraries EXCLUDE REGEX "\\.framework/")
        set(programs ${libraries})
        list(FILTER libraries INCLUDE REGEX "\\.dylib$")
        list(FILTER programs EXCLUDE REGEX "\\.dylib$")
        _clay_run(codesign --force --sign - ${libraries})
        _clay_run(codesign --force --sign - ${frameworks})
        _clay_run(codesign --force --sign - ${programs})
        _clay_run(codesign --verify --strict ${libraries} ${frameworks} ${programs})
    endif()

    # Nothing may link to or search a library outside the package and the system
    set(offenders "")
    foreach(f ${machos})
        file(RELATIVE_PATH rel "${root}" "${f}")
        _clay_links("${f}" deps)
        foreach(dep ${deps})
            if(NOT dep MATCHES "^(@|/System/|/usr/lib/)")
                list(APPEND offenders "${rel} links to ${dep}")
            elseif(NOT BUNDLE AND dep MATCHES "^@")
                # In a folder each of them has a single place to be
                get_filename_component(d "${f}" DIRECTORY)
                string(REGEX REPLACE "^@rpath/" "${root}/Frameworks/" held "${dep}")
                string(REGEX REPLACE "^@loader_path/" "${d}/" held "${held}")
                if(NOT EXISTS "${held}")
                    list(APPEND offenders "${rel} links to ${dep}, which nothing holds")
                endif()
            endif()
        endforeach()
        _clay_rpaths("${f}" rpaths)
        foreach(r ${rpaths})
            if(NOT r MATCHES "^@")
                list(APPEND offenders "${rel} has rpath ${r}")
            endif()
        endforeach()
    endforeach()
    list(LENGTH machos n)
    list(LENGTH offenders bad)
    foreach(o ${offenders})
        message("FAIL ${o}")
    endforeach()
    message(STATUS "clay_app_package: ${n} binaries, ${bad} reach outside the package")
    if(bad GREATER 0)
        message(FATAL_ERROR "clay_app_package: the package would load libraries from outside itself")
    endif()

    if(BUNDLE)
        _clay_run(ditto -c -k --sequesterRsrc --keepParent "${app}" "${zip}")
    else()
        if(FILES)
            file(COPY ${FILES} DESTINATION "${root}")
        endif()
        if(LICENSES)
            _clay_licenses("${root}" "${EXE};${PROGRAMS}")
        endif()
        # Without the build machine's attributes, for which every unpacker but
        # macOS' own makes a folder __MACOSX
        _clay_run(ditto -c -k --norsrc --noextattr --noqtn --noacl --keepParent "${root}" "${zip}")
    endif()
    message(STATUS "clay_app_package: ${zip}")

# -------------------------------------------------------------- Windows
elseif(PLATFORM STREQUAL "windows")

    set(pkg "${OUT_DIR}/${NAME}")
    set(zip "${OUT_DIR}/${FILE_NAME}-windows-${ARCH}.zip")
    file(REMOVE_RECURSE "${pkg}")
    file(REMOVE "${zip}")
    file(MAKE_DIRECTORY "${pkg}")

    # The app, Clayground's libraries and theirs (libdatachannel, ggml ...)
    # beside it, Clayground's QML modules in qml\ where clay_app's main looks
    # for them. The build's other executables stay out.
    set(own ${EXE} ${PROGRAMS})
    set(tools "")
    foreach(t ${QT_TOOLS})
        list(APPEND tools "${QT_BINS}/${t}.exe")
    endforeach()
    file(COPY ${own} ${tools} DESTINATION "${pkg}")
    file(GLOB dlls "${BIN_DIR}/*.dll")
    file(COPY ${dlls} DESTINATION "${pkg}")
    file(COPY "${QML_DIR}/" DESTINATION "${pkg}/qml")

    foreach(m ${WITHOUT})
        file(REMOVE "${pkg}/${m}.dll")
    endforeach()
    _clay_leave_out("${pkg}/qml" "" .dll)

    # Every program in the package, for the tools that look at each
    set(exes "")
    foreach(e ${own} ${tools})
        get_filename_component(n "${e}" NAME)
        list(APPEND exes "${pkg}/${n}")
    endforeach()

    # Qt and the Qt QML modules the app and Clayground import. Clayground's
    # libraries are named too: the app does not link them, so only that way
    # the Qt they link (Multimedia and its FFmpeg, Widgets, Concurrent) comes
    # along. The compiler runtime is copied below, as DLLs and not as an
    # installer to run first.
    file(GLOB clay_dlls "${pkg}/Clay*.dll")
    set(args --dir "${pkg}" --qmlimport "${pkg}/qml" --no-translations
             --no-compiler-runtime)
    foreach(d ${SCAN_DIRS})
        list(APPEND args --qmldir "${d}")
    endforeach()
    _clay_run("${TOOL}" ${args} ${exes} ${clay_dlls})

    _clay_drop_sql_drivers("${pkg}/sqldrivers" qsqlite.dll)
    # Qt's headless platform, for the app's start check (see macOS); and the one
    # that draws without a screen, for a program that is run by another
    file(COPY "${QT_PLUGINS}/platforms/qminimal.dll" DESTINATION "${pkg}/platforms")
    if(PROGRAMS)
        file(COPY "${QT_PLUGINS}/platforms/qoffscreen.dll" DESTINATION "${pkg}/platforms")
    endif()

    # What the package's binaries import and windeployqt did not bring: the
    # OpenSSL libdatachannel links, the compiler runtime, ggml's OpenMP.
    # Everything else Windows has.
    find_program(DUMPBIN dumpbin)
    if(NOT DUMPBIN)
        message(FATAL_ERROR "clay_app_package: no dumpbin - run the build from an MSVC developer shell")
    endif()
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL "dumpbin")
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${DUMPBIN}")
    file(TO_CMAKE_PATH "$ENV{SystemRoot}" system)
    string(TOLOWER "${system}/" system)
    # The compiler runtime, which the build machine has in System32 and a
    # player's may not; not Windows' own msvcp_win.dll or msvcp110_win.dll
    set(runtime "^(vcruntime|msvcp|vcomp|concrt)[0-9]+(_[0-9]+)?\\.dll$")

    # resolved: what the package's binaries import, resolved in dirs;
    # unresolved: what none of them holds
    function(_clay_imports dirs resolved unresolved)
        file(GLOB_RECURSE libs "${pkg}/*.dll")
        file(GET_RUNTIME_DEPENDENCIES
            EXECUTABLES ${exes}
            LIBRARIES ${libs}
            DIRECTORIES ${dirs}
            PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-"
            # Windows' own DLLs are not followed into, they import what only
            # Windows needs to hold; the compiler runtime is
            POST_EXCLUDE_REGEXES "^[A-Za-z]:[/\\\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\]"
            POST_INCLUDE_REGEXES "[/\\\\](vcruntime|msvcp|vcomp|concrt)[0-9]+(_[0-9]+)?\\.dll$"
            RESOLVED_DEPENDENCIES_VAR res
            UNRESOLVED_DEPENDENCIES_VAR unres
            CONFLICTING_DEPENDENCIES_PREFIX conflict)
        set(${resolved} "${res}" PARENT_SCOPE)
        set(${unresolved} "${unres}" PARENT_SCOPE)
    endfunction()

    file(TO_CMAKE_PATH "$ENV{PATH}" path)
    _clay_imports("${pkg};${QT_BINS};${BIN_DIR};${LIB_DIR};${SEARCH_DIRS};${path}" res unres)
    string(TOLOWER "${pkg}/" pkg_lower)
    foreach(dep ${res})
        file(TO_CMAKE_PATH "${dep}" dep)
        string(TOLOWER "${dep}" lower)
        get_filename_component(n "${lower}" NAME)
        string(FIND "${lower}" "${pkg_lower}" in_pkg)
        string(FIND "${lower}" "${system}" in_system)
        if(in_pkg EQUAL 0 OR (in_system EQUAL 0 AND NOT n MATCHES "${runtime}"))
            continue()
        endif()
        message(STATUS "clay_app_package: adding ${dep}")
        file(COPY "${dep}" DESTINATION "${pkg}")
    endforeach()

    # Nothing may import a DLL from outside the package but Windows itself,
    # and the compiler runtime a player's machine may lack has to be inside
    _clay_imports("${pkg}" res unres)
    set(offenders "")
    foreach(dep ${unres})
        list(APPEND offenders "nothing holds ${dep}")
    endforeach()
    foreach(dep ${res})
        file(TO_CMAKE_PATH "${dep}" dep)
        string(TOLOWER "${dep}" lower)
        get_filename_component(n "${lower}" NAME)
        string(FIND "${lower}" "${pkg_lower}" in_pkg)
        string(FIND "${lower}" "${system}" in_system)
        if(in_pkg EQUAL 0 OR (in_system EQUAL 0 AND NOT n MATCHES "${runtime}"))
            continue()
        endif()
        list(APPEND offenders "${dep} is outside the package")
    endforeach()
    list(LENGTH offenders bad)
    foreach(o ${offenders})
        message("FAIL ${o}")
    endforeach()
    message(STATUS "clay_app_package: ${bad} imports from outside the package")
    if(bad GREATER 0)
        message(FATAL_ERROR "clay_app_package: the package would load DLLs from outside itself")
    endif()

    if(FILES)
        file(COPY ${FILES} DESTINATION "${pkg}")
    endif()
    if(LICENSES)
        _clay_licenses("${pkg}" "${own}")
    endif()

    _clay_run("${CMAKE_COMMAND}" -E chdir "${OUT_DIR}"
              "${CMAKE_COMMAND}" -E tar cf "${zip}" --format=zip "${NAME}")
    message(STATUS "clay_app_package: ${zip}")

# ---------------------------------------------------------------- Linux
elseif(PLATFORM STREQUAL "linux")

    set(appdir "${OUT_DIR}/AppDir")
    set(image "${FILE_NAME}-linux-${ARCH}.AppImage")
    file(REMOVE_RECURSE "${appdir}")
    file(REMOVE "${OUT_DIR}/${image}")

    if(NOT LINUXDEPLOY)
        # A variable of its own: LINUXDEPLOY is passed, empty, and find_program
        # does not search for a variable that is set
        find_program(_linuxdeploy NAMES linuxdeploy linuxdeploy-${ARCH}.AppImage)
        set(LINUXDEPLOY "${_linuxdeploy}")
    endif()
    if(NOT LINUXDEPLOY)
        message(FATAL_ERROR "clay_app_package: no linuxdeploy - put linuxdeploy and "
            "linuxdeploy-plugin-qt on PATH (https://github.com/linuxdeploy/linuxdeploy/releases, "
            "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases) or set CLAY_LINUXDEPLOY")
    endif()
    # linuxdeploy and its Qt plugin are AppImages themselves; extracted they
    # run without FUSE, which containers and CI runners often lack
    set(ENV{APPIMAGE_EXTRACT_AND_RUN} 1)

    # The desktop entry and its icon, named after the executable as
    # linuxdeploy wants it
    file(WRITE "${OUT_DIR}/${APP}.desktop"
        "[Desktop Entry]\nType=Application\nName=${NAME}\nExec=${APP}\n"
        "Icon=${APP}\nCategories=Game;\n")
    configure_file("${ICON}" "${OUT_DIR}/${APP}.png" COPYONLY)

    # A Qt plugin that links a library this system lacks stops linuxdeploy
    # (the Qt kit's TIFF plugin wants libtiff.so.5, which Ubuntu 24.04 has
    # no more). Such plugins are left out: linuxdeploy-plugin-qt is given a
    # qmake that names a plugin directory without them.
    set(qmake "${TOOL}")
    set(broken "")
    file(GLOB_RECURSE plugins "${QT_PLUGINS}/*.so")
    foreach(p ${plugins})
        execute_process(COMMAND ldd "${p}" OUTPUT_VARIABLE out ERROR_QUIET)
        if(out MATCHES "not found")
            list(APPEND broken "${p}")
        endif()
    endforeach()
    if(broken)
        set(view "${OUT_DIR}/qt-plugins")
        file(REMOVE_RECURSE "${view}")
        foreach(p ${plugins})
            if(p IN_LIST broken)
                file(RELATIVE_PATH rel "${QT_PLUGINS}" "${p}")
                message(STATUS "clay_app_package: leaving out ${rel}, it links a library this system lacks")
                continue()
            endif()
            file(RELATIVE_PATH rel "${QT_PLUGINS}" "${p}")
            get_filename_component(sub "${view}/${rel}" DIRECTORY)
            file(MAKE_DIRECTORY "${sub}")
            file(CREATE_LINK "${p}" "${view}/${rel}" SYMBOLIC)
        endforeach()
        set(qmake "${OUT_DIR}/qmake")
        file(WRITE "${qmake}" "#!/bin/sh\n\"${TOOL}\" \"$@\" | sed 's|^QT_INSTALL_PLUGINS:.*|QT_INSTALL_PLUGINS:${view}|'\n")
        file(CHMOD "${qmake}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
             GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    endif()

    # The app's QML and all of Clayground's for the import scan, bin/qml as
    # where to find the modules; Clayground's libraries where the build put
    # them; Qt's headless platform for the app's start check (see macOS).
    list(JOIN SCAN_DIRS ":" scan)
    set(ENV{QMAKE} "${qmake}")
    set(ENV{QML_SOURCES_PATHS} "${scan}")
    set(ENV{QML_MODULES_PATHS} "${QML_DIR}")
    set(ENV{EXTRA_PLATFORM_PLUGINS} "libqminimal.so")
    set(ENV{LD_LIBRARY_PATH} "${LIB_DIR}:${BIN_DIR}:${QT_LIBS}:$ENV{LD_LIBRARY_PATH}")

    execute_process(COMMAND "${LINUXDEPLOY}" --appdir "${appdir}"
            --executable "${EXE}"
            --desktop-file "${OUT_DIR}/${APP}.desktop"
            --icon-file "${OUT_DIR}/${APP}.png"
            --plugin qt
        WORKING_DIRECTORY "${OUT_DIR}"
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "clay_app_package: linuxdeploy failed (${result})")
    endif()

    # clay_app's main adds <executable dir>/qml as an import path; the Qt
    # plugin put the modules in usr/qml.
    file(CREATE_LINK "../qml" "${appdir}/usr/bin/qml" SYMBOLIC)

    # Two plugins linuxdeploy-plugin-qt misses: SQLite, which
    # Clayground.Storage needs, and the FFmpeg backend of Qt Multimedia,
    # without which Clayground.Sound plays nothing. Copied in with what they
    # link, when the package carries the Qt library they belong to.
    set(extra "")
    file(GLOB has_sql "${appdir}/usr/lib/libQt6Sql.so*")
    if(has_sql AND EXISTS "${QT_PLUGINS}/sqldrivers/libqsqlite.so")
        list(APPEND extra sqldrivers/libqsqlite.so)
    endif()
    file(GLOB has_mm "${appdir}/usr/lib/libQt6Multimedia.so*")
    if(has_mm AND EXISTS "${QT_PLUGINS}/multimedia/libffmpegmediaplugin.so")
        list(APPEND extra multimedia/libffmpegmediaplugin.so)
    endif()
    set(deps_only "")
    foreach(p ${extra})
        get_filename_component(sub "${p}" DIRECTORY)
        file(COPY "${QT_PLUGINS}/${p}" DESTINATION "${appdir}/usr/plugins/${sub}")
        list(APPEND deps_only --deploy-deps-only "${appdir}/usr/plugins/${sub}")
    endforeach()
    if(EXISTS "${appdir}/usr/plugins/sqldrivers")
        _clay_drop_sql_drivers("${appdir}/usr/plugins/sqldrivers" libqsqlite.so)
    endif()

    set(ENV{LDAI_OUTPUT} "${image}")
    execute_process(COMMAND "${LINUXDEPLOY}" --appdir "${appdir}" ${deps_only}
            --output appimage
        WORKING_DIRECTORY "${OUT_DIR}"
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "clay_app_package: linuxdeploy failed to write the AppImage (${result})")
    endif()
    message(STATUS "clay_app_package: ${OUT_DIR}/${image}")

else()
    message(FATAL_ERROR "clay_app_package: unknown platform '${PLATFORM}'")
endif()
