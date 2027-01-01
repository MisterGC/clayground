cmake_minimum_required(VERSION 3.16)
project (claytoolscommon)
find_package(Qt6 REQUIRED COMPONENTS Core)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

add_library (${PROJECT_NAME} STATIC
    clayconvertercommand.cpp
    claydwgconverter.cpp
    claydwgwriter.cpp
    clayfilesysobserver.cpp
    claylifeline.cpp
    clayshaderbaker.cpp
    clayutf8.cpp
    dojoignore.cpp
    utilityfunctions.cpp
)

target_include_directories(${PROJECT_NAME} PUBLIC .)
# Where --lab-src finds the kernel (#570). On this one file only: the paths
# are absolute, and ccache keys a file on its definitions, so the other files
# stay shared between worktrees.
set_source_files_properties(utilityfunctions.cpp PROPERTIES COMPILE_DEFINITIONS
    "CLAY_LAB_SRC_IMPORT_DIR=\"${CLAY_LAB_SRC_IMPORT_DIR}\";CLAY_LAB_SRC_DIR=\"${CLAY_LAB_SRC_DIR}\"")
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
target_link_libraries(${PROJECT_NAME}
PUBLIC
  Qt::Core
)

# The top level calls enable_testing() but not include(CTest), so BUILD_TESTING
# is undefined unless somebody sets it - default it to on, like the other tests.
if(NOT EMSCRIPTEN AND (NOT DEFINED BUILD_TESTING OR BUILD_TESTING))
    add_subdirectory(tests)
endif()

