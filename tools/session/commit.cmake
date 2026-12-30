# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes down which commit Clayground is built from (#788):
#
#   cmake -DSOURCE=<Clayground> -DOUT=<dir> -DGIT=<git> -P commit.cmake
#
#   <OUT>/commit.txt     the full hash, with " with changes" behind it when what
#                        is built has changes that are not committed; "unknown"
#                        for source without git, or when git cannot tell. A
#                        package of the Dojo carries it.
#   <OUT>/claycommit.h   the same for people, the hash cut to eight characters
#
# Run by every build and not by configure, which a new commit does not start
# again. Files are only touched when they change, so nothing else is built.

cmake_minimum_required(VERSION 3.20)

# What ends up in the Dojo and the headset's app. A changed sandbox, lab or page
# is no change of theirs: quest-run --sbx would install the app again for each.
set(built CMakeLists.txt VERSION cmake plugins thirdparty tools examples/xr-meet)

set(commit "")
if(GIT)
    # Unpacked into a folder of another repository it is not that one's commit
    execute_process(COMMAND "${GIT}" rev-parse --show-prefix HEAD WORKING_DIRECTORY "${SOURCE}"
        OUTPUT_VARIABLE out RESULT_VARIABLE failed ERROR_QUIET)
    if(NOT failed AND out MATCHES "^\n([0-9a-f]+)")
        set(commit "${CMAKE_MATCH_1}")
    endif()
endif()

if(commit)
    string(SUBSTRING "${commit}" 0 8 short)
    execute_process(COMMAND "${GIT}" status --porcelain --untracked-files=no
            --ignore-submodules=untracked -- ${built}
        WORKING_DIRECTORY "${SOURCE}" OUTPUT_VARIABLE changes RESULT_VARIABLE failed)
    if(failed)
        # A broken submodule, for one: no answer is not "no changes"
        set(commit "unknown")
        set(short "unknown")
    elseif(changes)
        string(APPEND commit " with changes")
        string(APPEND short " with changes")
    endif()
else()
    set(commit "unknown")
    set(short "unknown")
endif()

# Scripts read this one: the same on Windows
file(CONFIGURE OUTPUT "${OUT}/commit.txt" CONTENT "${commit}\n" NEWLINE_STYLE LF)
file(CONFIGURE OUTPUT "${OUT}/claycommit.h" CONTENT "#define CLAY_COMMIT \"${short}\"\n")
