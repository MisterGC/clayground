cmake_minimum_required(VERSION 3.16)
project (claysession)

# A sandbox of somebody else's computer on this one: fetched, checked and kept
# whole. What fetches it is the same for the cable (quest-run --sbx, #676) and
# for a session (#743).
find_package(Qt6 REQUIRED COMPONENTS Core Network)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

add_library (${PROJECT_NAME} STATIC
    carrier.cpp
    carrier.h
    livesource.cpp
    livesource.h
)

target_include_directories(${PROJECT_NAME} PUBLIC .)
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
target_link_libraries(${PROJECT_NAME}
PUBLIC
  Qt::Core
  Qt::Network
)
