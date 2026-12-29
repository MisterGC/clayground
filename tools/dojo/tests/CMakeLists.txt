# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Tests that start the Dojo itself, with its live loader

find_package(Qt6 REQUIRED COMPONENTS Core Test)

add_executable(tst_dojo_end tst_dojo_end.cpp)
set_target_properties(tst_dojo_end PROPERTIES AUTOMOC ON)
target_compile_definitions(tst_dojo_end PRIVATE
    DOJO_BIN="$<TARGET_FILE:claydojo>"
)
target_link_libraries(tst_dojo_end PRIVATE
    Qt6::Core
    Qt6::Test
)
add_dependencies(tst_dojo_end claydojo clayliveloader clay_qml_modules)
add_test(NAME dojo_end COMMAND tst_dojo_end)
# The loader's label by hand: the test does not name the program in its command
set_tests_properties(dojo_end PROPERTIES
    LABELS "dojo;integration;tools/loader"
    ENVIRONMENT "QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
    PROCESSORS 2
    TIMEOUT 240
)
