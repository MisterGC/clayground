# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# quest-run and quest-upload build nothing here - stdlib-only python3 scripts,
# like lab-check. This file exists so their suites reach CTest. The suites run
# the commands against stand-ins for adb, Qt, the Android tools and Meta's
# upload tool, which are scripts with a "#!" line: not on Windows. Nothing is
# uploaded. live_server is what quest-run --sbx hands a sandbox out with (#676);
# its suite asks it for files over 127.0.0.1.

if(BUILD_TESTING AND NOT WIN32)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        foreach(_quest_test quest_run quest_for quest_sandbox quest_upload live_server)
            add_test(NAME ${_quest_test}
                COMMAND ${Python3_EXECUTABLE}
                        ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_${_quest_test}_tests.py)
            set_tests_properties(${_quest_test} PROPERTIES LABELS "tools" TIMEOUT 120)
        endforeach()
    endif()
endif()
