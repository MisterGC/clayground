# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# quest-run builds nothing here - a stdlib-only python3 script, like lab-check.
# This file exists so its suite reaches CTest. The suite runs the command
# against stand-ins for adb, Qt and the Android tools, which are scripts with a
# "#!" line: not on Windows.

if(BUILD_TESTING AND NOT WIN32)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME quest_run
            COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_quest_run_tests.py)
        set_tests_properties(quest_run PROPERTIES LABELS "tools" TIMEOUT 120)
    endif()
endif()
