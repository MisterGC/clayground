cmake_minimum_required(VERSION 3.16)
project (claysession)

# A sandbox of somebody else's computer on this one: fetched, checked and kept
# whole. What fetches it is the same for the cable (quest-run --sbx, #676) and
# for a session (#743), whose two sides are here as well.
#
# It runs what somebody else sends. So it is no plugin an app could import, and
# clay_app() refuses to build it into an app that is not marked DEVELOPMENT.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

add_library (${PROJECT_NAME} STATIC
    agentfigure.cpp
    agentfigure.h
    agentlistener.cpp
    agentlistener.h
    agentpose.cpp
    agentpose.h
    agentshare.cpp
    agentshare.h
    agentsound.cpp
    agentsound.h
    agentvoice.cpp
    agentvoice.h
    cadstore.cpp
    cadstore.h
    carrier.cpp
    carrier.h
    commit.cpp
    cpace.cpp
    cpace.h
    livesource.cpp
    livesource.h
    notetalk.cpp
    notetalk.h
    picturerate.cpp
    picturerate.h
    pushtotalk.cpp
    pushtotalk.h
    relaysettings.cpp
    relaysettings.h
    sandboxshare.cpp
    sandboxshare.h
    scenelanguage.cpp
    scenelanguage.h
    session.cpp
    session.h
    sessioncarrier.cpp
    sessioncarrier.h
    sessioncode.cpp
    sessioncode.h
    sessionnotefile.h
)

# How a person looks to the others is the example's (#702): one body, one way to
# send it
set(_meet ${CMAKE_CURRENT_SOURCE_DIR}/../../examples/xr-meet)
set_source_files_properties(${_meet}/Person.qml PROPERTIES QT_RESOURCE_ALIAS Person.qml)
set_source_files_properties(${_meet}/poses.js PROPERTIES QT_RESOURCE_ALIAS poses.js)
# And a beam looks as it does in a headset (#734). The files that draw it know
# nothing of VR, so a build without Qt's VR module has them, too.
set(_xr ${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/clay_xr)
# So do the notes in a scene (#735) and what is drawn of them (#747).
set(_from_xr HandRay.qml hand_ray.vert hand_ray.frag
             SceneNotes.qml NoteMarks.qml note_mark.vert note_mark.frag)
foreach(_file ${_from_xr})
    set_source_files_properties(${_xr}/${_file} PROPERTIES QT_RESOURCE_ALIAS ${_file})
endforeach()
list(TRANSFORM _from_xr PREPEND ${_xr}/)
qt_add_resources(${PROJECT_NAME} claysession_qml
    PREFIX "/claysession"
    FILES SessionRoom.qml AgentBoard.qml AgentCharacter.qml AgentSound.qml Beam.qml NoteFile.qml ${_meet}/Person.qml ${_meet}/poses.js
          ${_from_xr}
)

target_include_directories(${PROJECT_NAME} PUBLIC .)
# Clayground's own, also where a game pulls it in with a version of its own
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION _clayground_version LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    CLAY_SESSION_VERSION="${_clayground_version}")
# And the commit it is built from (#788), asked for by each build. Whatever has
# this library says it; the Dojo's package takes commit.txt along.
find_package(Git QUIET)
set(_commit_dir ${CMAKE_BINARY_DIR}/clay_commit)
add_custom_target(clay_commit
    COMMAND ${CMAKE_COMMAND} "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../.." "-DOUT=${_commit_dir}"
            "-DGIT=${GIT_EXECUTABLE}" -P ${CMAKE_CURRENT_SOURCE_DIR}/commit.cmake
    BYPRODUCTS ${_commit_dir}/claycommit.h ${_commit_dir}/commit.txt
    COMMENT "Asking git for the commit"
    VERBATIM)
add_dependencies(${PROJECT_NAME} clay_commit)
target_include_directories(${PROJECT_NAME} PRIVATE ${_commit_dir})
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)
target_link_libraries(${PROJECT_NAME}
PUBLIC
  Clayground::CadModel
  clayscene
  Qt::Core
  Qt::Gui
  Qt::Network
  Qt::Qml
  Qt::Quick
)

if(BUILD_TESTING AND NOT (ANDROID OR IOS OR EMSCRIPTEN))
    find_package(Qt6 REQUIRED COMPONENTS Test)
    # Both sides in one process, with nothing but function calls in between:
    # what goes, what is refused, and who gets an answer
    # With CadFile compiled in: it reads what a friend gets, and why one is missing
    set(_cad ${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/clay_cad)
    add_executable(tst_session tests/tst_session.cpp ${_cad}/cadfile.cpp ${_cad}/cadfile.h)
    target_include_directories(tst_session PRIVATE ${_cad})
    target_link_libraries(tst_session PRIVATE claysession Qt6::Qml Qt6::Test)
    target_compile_definitions(tst_session PRIVATE
        CAD_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/clay_cad/tests/data")
    add_test(NAME session COMMAND tst_session)
    set_tests_properties(session PROPERTIES
        LABELS "tools"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 120)

    # Over the internet (#796), through a meeting server of the test's own. It
    # needs Qt WebSockets, as the scripted agent does (tools/agent).
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS WebSockets)
    if(TARGET Qt6::WebSockets)
        add_library(claysession_meeting STATIC EXCLUDE_FROM_ALL
            tests/meetingserver.cpp tests/meetingserver.h
            tests/relayserver.cpp tests/relayserver.h)
        target_include_directories(claysession_meeting PUBLIC tests)
        target_link_libraries(claysession_meeting PUBLIC Qt6::Core Qt6::Network Qt6::WebSockets)

        # Beside the modules, as the loader's tests are (#787)
        add_executable(tst_session_internet tests/tst_session_internet.cpp)
        target_link_libraries(tst_session_internet PRIVATE claysession claysession_meeting Qt6::Test)
        add_dependencies(tst_session_internet clay_qml_modules)
        # Four, so that none is long: the way in, who cheats, no way in, and a
        # server that goes on talking
        add_test(NAME session_internet COMMAND tst_session_internet
            aSessionComesAbout anotherCodeOpensNothing theWiFiAsksNobodyOutside settingsThatAreNone)
        add_test(NAME session_internet_cheated COMMAND tst_session_internet
            oneTryOnEachConnection manyCodesInARow somebodyElseAnswersInItsPlace somebodyInBetweenGetsNothing
            aChangedConnectionIsNone)
        add_test(NAME session_internet_trouble COMMAND tst_session_internet
            theServerIsGoneAndBack theSessionGoesOnWithoutTheServer nobodyIsThereYet theDigitsAreTaken)
        # How long it is tried, and who stops it (#870)
        add_test(NAME session_internet_tried COMMAND tst_session_internet
            aTryEndsAfterThirtySeconds)
        add_test(NAME session_internet_ended COMMAND tst_session_internet whyItEnded aSceneThatLoadsLater)
        add_test(NAME session_internet_dropped COMMAND tst_session_internet aDropBeforeTheSceneIsHere)
        add_test(NAME session_internet_stopped COMMAND tst_session_internet
            whoIsConnectedIsNotSentAway whoStopsIsFreeAtOnce anOldTryDoesNotReachTheNext)
        add_test(NAME session_internet_later COMMAND tst_session_internet whatTheServerSaysLaterChangesNothing)
        # What is no offer, no answer and no candidate, and who hangs up (#833)
        add_test(NAME session_internet_broken COMMAND tst_session_internet aBrokenMessageChangesNothing)
        add_test(NAME session_internet_broken_way COMMAND tst_session_internet
            brokenOffersTakeNoPlaces aBrokenMessageOnTheWay whoHangsUpOnTheWiFiEndsNothing)
        add_test(NAME session_internet_broken_back COMMAND tst_session_internet aBrokenMessageOnTheWayBack)
        # And through a relay server, which is on this computer as well (#797)
        add_test(NAME session_internet_relay COMMAND tst_session_internet
            aRelayGetsThemThrough theLoginStaysWithTheHost)
        add_test(NAME session_internet_relay_other COMMAND tst_session_internet
            aRelayThatGetsThroughFirst nobodyGoesThroughARelayWithoutNeed aRelayThatDoesNotAnswer theFileOfARelay)
        # A connection that is gone for a while, both ways (#325)
        add_test(NAME session_internet_away COMMAND tst_session_internet whoDropsOutComesBack)
        set_tests_properties(session_internet session_internet_cheated session_internet_trouble session_internet_tried session_internet_later
                             session_internet_ended session_internet_dropped session_internet_stopped
                             session_internet_broken session_internet_broken_way session_internet_broken_back
                             session_internet_relay session_internet_relay_other
                             session_internet_away PROPERTIES
            LABELS "network;integration;tools;plugins/clay_network"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_FORCE_STDERR_LOGGING=1"
            TIMEOUT 180)
    else()
        message(STATUS "Qt WebSockets not found: sessions over the internet are not tested")
    endif()

    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND AND GIT_EXECUTABLE)
        add_test(NAME session_commit
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_commit_tests.py
                    ${CMAKE_COMMAND} ${GIT_EXECUTABLE})
        set_tests_properties(session_commit PROPERTIES LABELS "tools;unit" TIMEOUT 60)
    endif()
endif()
