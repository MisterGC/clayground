# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# The DXF reader on files written for it (#663). Qt Core and Qt Test alone:
# no window, no QML.

find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(tst_clay_cad_dxf_reader tst_dxf_reader.cpp)
set_target_properties(tst_clay_cad_dxf_reader PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_clay_cad_dxf_reader PRIVATE
    CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(tst_clay_cad_dxf_reader PRIVATE Clayground::CadModel Qt6::Test)

add_test(NAME clay_cad_dxf_reader COMMAND tst_clay_cad_dxf_reader)
set_tests_properties(clay_cad_dxf_reader PROPERTIES LABELS "clay_cad;unit")
