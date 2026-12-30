# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# CI's helpers build nothing - stdlib-only python3, like verify.sh's
# selector. This file exists so their suite reaches CTest.

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME ci_ctest_retry
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_ctest_retry_tests.py
                ${CMAKE_COMMAND} ${CMAKE_CTEST_COMMAND} ${CMAKE_GENERATOR})
    set_tests_properties(ci_ctest_retry PROPERTIES LABELS "tools;unit" TIMEOUT 60)

    # .github/scripts/qt_cve_check.py, which can stop a release; no network
    add_test(NAME ci_qt_cve_check
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_qt_cve_check_tests.py)
    set_tests_properties(ci_qt_cve_check PROPERTIES LABELS "tools;unit" TIMEOUT 30)

    # cmake/clay_app/licenses.py, the licence texts of a Windows package (#786)
    add_test(NAME ci_package_licenses
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_package_licenses_tests.py)
    set_tests_properties(ci_package_licenses PROPERTIES LABELS "tools;unit" TIMEOUT 30)

    # run_on_package.py, which says whether the packaged Dojo is good (#786)
    add_test(NAME ci_run_on_package
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_run_on_package_tests.py)
    set_tests_properties(ci_run_on_package PROPERTIES LABELS "tools;unit" TIMEOUT 60)
endif()
