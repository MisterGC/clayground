# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# The DXF reader on files written for it (#663), its blocks and solid bodies
# (#855). Qt Core and Qt Test alone: no window, no QML.

find_package(Qt6 REQUIRED COMPONENTS Test Gui Qml)

foreach(_test dxf_reader blocks solid_bodies)
    add_executable(tst_clay_cad_${_test} tst_${_test}.cpp)
    set_target_properties(tst_clay_cad_${_test} PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_clay_cad_${_test} PRIVATE
        CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
    target_link_libraries(tst_clay_cad_${_test} PRIVATE Clayground::CadModel Qt6::Test)

    add_test(NAME clay_cad_${_test} COMMAND tst_clay_cad_${_test})
    set_tests_properties(clay_cad_${_test} PROPERTIES LABELS "clay_cad;unit")
endforeach()

# CadFile itself, compiled in rather than taken from its module: the test puts
# a stand-in for the dojo's converter in its way.
add_executable(tst_clay_cad_loading tst_cadfile_loading.cpp ../cadfile.cpp ../cadfile.h)
set_target_properties(tst_clay_cad_loading PROPERTIES AUTOMOC ON)
target_include_directories(tst_clay_cad_loading PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_definitions(tst_clay_cad_loading PRIVATE
    CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(tst_clay_cad_loading PRIVATE
    Clayground::CadModel Qt6::Gui Qt6::Qml Qt6::Test)
add_test(NAME clay_cad_loading COMMAND tst_clay_cad_loading)
set_tests_properties(clay_cad_loading PROPERTIES LABELS "clay_cad;unit")
