# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes the example's drawing again with make_pavilion.py and compares it
# with the committed pavilion.dxf (#666).
file(REMOVE_RECURSE ${OUT_DIR})
file(MAKE_DIRECTORY ${OUT_DIR})
execute_process(COMMAND ${PYTHON} ${SOURCE_DIR}/make_pavilion.py ${OUT_DIR}
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "make_pavilion.py failed: ${rc}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files
                        ${SOURCE_DIR}/pavilion.dxf ${OUT_DIR}/pavilion.dxf
                RESULT_VARIABLE same)
if(NOT same EQUAL 0)
    message(FATAL_ERROR "pavilion.dxf is not what make_pavilion.py writes - "
                        "run: python3 make_pavilion.py ${SOURCE_DIR}")
endif()
message(STATUS "pavilion.dxf is what make_pavilion.py writes")
