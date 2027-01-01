# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# The DXF reader on files written for it (#663), its blocks and solid bodies
# (#855), and the writer, whose files the reader reads back (#857). Qt Core and Qt Test alone: no window, no QML.

find_package(Qt6 REQUIRED COMPONENTS Test Gui Qml)

foreach(_test dxf_reader blocks solid_bodies dxf_writer ready_file)
    add_executable(tst_clay_cad_${_test} tst_${_test}.cpp)
    set_target_properties(tst_clay_cad_${_test} PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_clay_cad_${_test} PRIVATE
        CLAY_CAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
    target_link_libraries(tst_clay_cad_${_test} PRIVATE Clayground::CadModel Qt6::Test)

    add_test(NAME clay_cad_${_test} COMMAND tst_clay_cad_${_test})
    set_tests_properties(clay_cad_${_test} PROPERTIES LABELS "clay_cad;unit")
endforeach()
# Whether a file that a script writes again is the same drawing (#856)
add_executable(cad_same_drawing same_drawing.cpp)
target_link_libraries(cad_same_drawing PRIVATE Clayground::CadModel)
# For the matrices it turns boxes with; the writer itself needs Qt Core alone
target_link_libraries(tst_clay_cad_dxf_writer PRIVATE Qt6::Gui)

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

# What a second program says about a written file (#857): ezdxf checks it, and
# finds the texts, which Clayground does not read; LibreDWG makes a DWG of it
# and reads that again. Neither is needed to build or run Clayground, so the test is
# skipped without them. CLAY_EZDXF_PYTHON in the environment names a Python
# that has ezdxf; dxf2dwg and dwg2dxf are found on the PATH.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND NOT EMSCRIPTEN)
    add_test(NAME clay_cad_second_program
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/second_program.py
                $<TARGET_FILE:tst_clay_cad_dxf_writer>)
    set_tests_properties(clay_cad_second_program PROPERTIES
        LABELS "clay_cad" SKIP_RETURN_CODE 77)
endif()
