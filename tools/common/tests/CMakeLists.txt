# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Tests for tools/common utilities

find_package(Qt6 REQUIRED COMPONENTS Core Test)

add_executable(tst_dojoignore tst_dojoignore.cpp)
set_target_properties(tst_dojoignore PROPERTIES AUTOMOC ON)
target_link_libraries(tst_dojoignore PRIVATE
    claytoolscommon
    Qt6::Core
    Qt6::Test
)
add_test(NAME dojoignore_unit COMMAND tst_dojoignore)
set_tests_properties(dojoignore_unit PROPERTIES LABELS "dojo;unit")

# In a folder of its own: the test puts a qsb beside its program, and in bin/
# the loaders of other tests would take it (#783)
add_executable(tst_shaderbaker tst_shaderbaker.cpp)
set_target_properties(tst_shaderbaker PROPERTIES
    AUTOMOC ON
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/shaderbaker
)
target_link_libraries(tst_shaderbaker PRIVATE
    claytoolscommon
    Qt6::Core
    Qt6::Test
)
add_test(NAME shaderbaker_unit COMMAND tst_shaderbaker)
set_tests_properties(shaderbaker_unit PROPERTIES LABELS "dojo;unit")

# The DWG converter without waiting (#855), and the one the other way round
# (#857); both start this test's own program as the converter.
add_executable(tst_dwgconverter tst_dwgconverter.cpp)
set_target_properties(tst_dwgconverter PROPERTIES AUTOMOC ON)
target_link_libraries(tst_dwgconverter PRIVATE
    claytoolscommon
    Qt6::Core
    Qt6::Test
)
add_test(NAME dwgconverter_unit COMMAND tst_dwgconverter)
set_tests_properties(dwgconverter_unit PROPERTIES LABELS "dojo;unit")
