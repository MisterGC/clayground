cmake_minimum_required(VERSION 3.16)
project (clayagent)

# Talking to an agent about the scene that is shown (#761): the agent's service
# and the one for speech, each a program of its own on this computer, and what
# goes on between a question that was recorded and an answer to be played.
#
# It opens no microphone and plays nothing. A recording goes in and sounds come
# out, so it does not matter where the question was asked and who hears it.
find_package(Qt6 REQUIRED COMPONENTS Core Network)
# Not every Qt that builds Clayground has it, and only --agent needs it
find_package(Qt6 QUIET OPTIONAL_COMPONENTS WebSockets)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

add_library (${PROJECT_NAME} STATIC
    agentlink.cpp
    agentlink.h
    agentmarks.cpp
    agentmarks.h
    agentreference.cpp
    agentreference.h
    agentsettings.cpp
    agentsettings.h
    agenttalk.cpp
    agenttalk.h
    languagechoice.cpp
    languagechoice.h
    speechservice.cpp
    speechservice.h
)

# What a scene can use of Clayground, for the agent to look up (#801)
file(GLOB _pages RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS reference/*.md)
qt_add_resources(${PROJECT_NAME} clayagent_reference
    PREFIX "/clayagent"
    FILES ${_pages}
)

target_include_directories(${PROJECT_NAME} PUBLIC .)
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
target_link_libraries(${PROJECT_NAME}
PUBLIC
  Qt::Core
  Qt::Network
)
if(TARGET Qt6::WebSockets)
    target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::WebSockets)
    target_compile_definitions(${PROJECT_NAME} PRIVATE CLAY_AGENT_WEBSOCKETS)
else()
    message(STATUS "Qt WebSockets not found: the Dojo is built without --agent")
endif()

if(BUILD_TESTING AND TARGET Qt6::WebSockets)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    # What an agent's service and a speech service say, from a script. The
    # loader's test uses them, too.
    add_library(clayagent_scripted STATIC EXCLUDE_FROM_ALL
        tests/scriptedservices.cpp tests/scriptedservices.h)
    target_include_directories(clayagent_scripted PUBLIC tests)
    target_link_libraries(clayagent_scripted PUBLIC clayagent Qt6::WebSockets)

    # A question that was recorded and the answer to be played, without a
    # microphone, a sound or a model
    add_executable(tst_agent tests/tst_agent.cpp)
    target_link_libraries(tst_agent PRIVATE clayagent clayagent_scripted Qt6::Test)
    add_test(NAME agent COMMAND tst_agent)
    set_tests_properties(agent PROPERTIES LABELS "tools" TIMEOUT 120)
endif()
