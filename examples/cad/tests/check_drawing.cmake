# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes an example's drawing again with SCRIPT and compares it with the
# committed DRAWING (#666). SCRIPT writes a file of DRAWING's name into the
# folder it is given.
file(REMOVE_RECURSE ${OUT_DIR})
file(MAKE_DIRECTORY ${OUT_DIR})
get_filename_component(script ${SCRIPT} NAME)
get_filename_component(drawing ${DRAWING} NAME)
execute_process(COMMAND ${PYTHON} ${SCRIPT} ${OUT_DIR}
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${script} failed: ${rc}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files
                        ${DRAWING} ${OUT_DIR}/${drawing}
                RESULT_VARIABLE same)
if(NOT same EQUAL 0)
    get_filename_component(folder ${DRAWING} DIRECTORY)
    message(FATAL_ERROR "${drawing} is not what ${script} writes - "
                        "run: python3 ${SCRIPT} ${folder}")
endif()
message(STATUS "${drawing} is what ${script} writes")
