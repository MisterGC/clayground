# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Tests for ClayInspector (Clay Crew file-based protocol)

find_package(Qt6 REQUIRED COMPONENTS Test Quick Qml QuickWidgets)

# --- Unit tests (no GUI, null container) ---
add_executable(tst_inspector_unit
    tst_inspector_unit.cpp
    ../clayinspector.cpp
    ../clayinspector.h
    ../claycontrols.cpp
    ../claycontrols.h
    hotreloadcontainer_stub.cpp
)

set_target_properties(tst_inspector_unit PROPERTIES AUTOMOC ON)

target_include_directories(tst_inspector_unit PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_BINARY_DIR}/tst_inspector_unit_autogen/include
)

target_link_libraries(tst_inspector_unit PRIVATE
    clayscene
    Qt6::Core
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickWidgets
)

add_test(NAME inspector_unit COMMAND tst_inspector_unit)
set_tests_properties(inspector_unit PROPERTIES LABELS "inspector;unit")

# --- Annotation surface (issue #182): store + the surface driven for real ---
add_executable(tst_annotations
    tst_annotations.cpp
    ../clayannotationstore.cpp
    ../clayannotationstore.h
    ../clayinspector.cpp
    ../clayinspector.h
    ../claycontrols.cpp
    ../claycontrols.h
    ../clayliveloader.cpp
    ../clayliveloader.h
    ../hotreloadcontainer.cpp
    ../hotreloadcontainer.h
    ../mainwindow.cpp
    ../mainwindow.h
    ../agentmode.cpp
    ../agentmode.h
    ../agentmouse.cpp
    ../agentmouse.h
    ../agentcarry.cpp
    ../agentcarry.h
    ../agentglide.cpp
    ../agentglide.h
    ../agentoutcome.cpp
    ../agentoutcome.h
    ../agentpicture.cpp
    ../agentpicture.h
    ../agentplace.cpp
    ../agentplace.h
    ../agentpresence.cpp
    ../agentpresence.h
    ../agentstay.cpp
    ../agentstay.h
    ../agentview.cpp
    ../agentview.h
    ../talkkey.cpp
    ../talkkey.h
    ../retroeffect.cpp
    ../retroeffect.h
    ../notecard.cpp
        ../notecard.h
        ../sessionmode.cpp
    ../sessionmode.h
    ../sessionpage.cpp
    ../sessionpage.h
    ../viewplace.cpp
    ../viewplace.h
    ../xrmode.cpp
    ../xrmode.h
    ../qmlres.qrc
)

set_target_properties(tst_annotations PROPERTIES AUTOMOC ON AUTORCC ON)

target_compile_definitions(tst_annotations PRIVATE
    SRCDIR="${CMAKE_CURRENT_SOURCE_DIR}"
    CLAY_LOADER_VERSION="${CLAYGROUND_PROJECT_VERSION}"
)

target_include_directories(tst_annotations PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_BINARY_DIR}/tst_annotations_autogen/include
)

target_link_libraries(tst_annotations PRIVATE
    claytoolscommon
    clayscene
    claysession
    clayagent
    Qt6::Core
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::QuickWidgets
    Qt6::Widgets
)

add_test(NAME annotations
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/run_logged.cmake
            $<TARGET_FILE:tst_annotations>
            ${CMAKE_CURRENT_BINARY_DIR}/tst_annotations.log)
set_tests_properties(annotations PROPERTIES
    LABELS "annotations;gui"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 120
)

# --- A session (#743): a real loader with --share, and the window of somebody
# who joins it, driven here. In bin/, beside the modules' libraries, which is
# where Windows looks for them (#787). ---
add_executable(tst_loader_session
    tst_session.cpp
    linesin.cpp
    linesin.h
    ../clayannotationstore.cpp
    ../clayannotationstore.h
    ../clayinspector.cpp
    ../clayinspector.h
    ../claycontrols.cpp
    ../claycontrols.h
    ../clayliveloader.cpp
    ../clayliveloader.h
    ../hotreloadcontainer.cpp
    ../hotreloadcontainer.h
    ../mainwindow.cpp
    ../mainwindow.h
    ../agentmode.cpp
    ../agentmode.h
    ../agentmouse.cpp
    ../agentmouse.h
    ../agentcarry.cpp
    ../agentcarry.h
    ../agentglide.cpp
    ../agentglide.h
    ../agentoutcome.cpp
    ../agentoutcome.h
    ../agentpicture.cpp
    ../agentpicture.h
    ../agentplace.cpp
    ../agentplace.h
    ../agentpresence.cpp
    ../agentpresence.h
    ../agentstay.cpp
    ../agentstay.h
    ../agentview.cpp
    ../agentview.h
    ../talkkey.cpp
    ../talkkey.h
    ../retroeffect.cpp
    ../retroeffect.h
    ../notecard.cpp
    ../notecard.h
    ../sessionmode.cpp
    ../sessionmode.h
    ../sessionpage.cpp
    ../sessionpage.h
    ../viewplace.cpp
    ../viewplace.h
    ../xrmode.cpp
    ../xrmode.h
    ../qmlres.qrc
)
set_target_properties(tst_loader_session PROPERTIES AUTOMOC ON AUTORCC ON)
target_compile_definitions(tst_loader_session PRIVATE
    LOADER_BIN="$<TARGET_FILE:clayliveloader>"
    HALL_DIR="${CMAKE_SOURCE_DIR}/examples/xr-hall"
    PLANT_DIR="${CMAKE_SOURCE_DIR}/examples/cad-plant"
    CAD_DATA_DIR="${CMAKE_SOURCE_DIR}/plugins/clay_cad/tests/data"
    ROOM_DIR="${CMAKE_SOURCE_DIR}/examples/empty-room"
    CLAY_LOADER_VERSION="${CLAYGROUND_PROJECT_VERSION}"
)
target_include_directories(tst_loader_session PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(tst_loader_session PRIVATE
    claytoolscommon
    clayscene
    claysession
    clayagent
    Qt6::Core
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::QuickWidgets
    Qt6::Widgets
)
# What a session over the internet meets at (#796), and what one on the Wi-Fi
# has to leave alone
if(TARGET claysession_meeting)
    target_link_libraries(tst_loader_session PRIVATE claysession_meeting)
    target_compile_definitions(tst_loader_session PRIVATE CLAY_MEETING_SERVER)
endif()
add_dependencies(tst_loader_session clayliveloader clay_qml_modules)
add_test(NAME loader_session COMMAND tst_loader_session)
# Real connections, held against the clock, as the other network tests. All
# session tests read what the other processes log, which on Windows goes to the
# debugger when there is no console, hence QT_FORCE_STDERR_LOGGING
set_tests_properties(loader_session PROPERTIES
    LABELS "network;integration;plugins/clay_network;plugins/clay_cad;plugins/clay_cad3d;examples/empty-room;examples/cad-plant"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1;QT_FORCE_STDERR_LOGGING=1"
    PROCESSORS 3
    TIMEOUT 360
)
# The same over the internet, in three parts beside each other: saves and who
# gets in, heads, hands and pointers, and notes
if(TARGET claysession_meeting)
    add_test(NAME loader_session_internet COMMAND tst_loader_session
        aFriendSeesEverySave aSaveWithAnErrorReachesNobody nothingRunsBeforeTheAnswer aWrongCodeOpensNothing
        whoCannotProveTheCodeIsNoHost whoLeavesKeepsNothing theHostEndsIt theHostComesBack
        anotherHostWithTheCodeIsAskedAbout theDoorAloneIsNotEnough anotherVersionIsSaid whoWaitsSeesItAndCanStop)
    add_test(NAME loader_session_internet_away COMMAND tst_loader_session
        whoDropsOutStaysWhereTheyWere whoDoesNotComeBackIsTakenOut)
    add_test(NAME loader_session_internet_people COMMAND tst_loader_session
        eachSeesWhereTheOtherIs everybodyStaysWhereTheyStand aBeamFromAHeadset aBeamIsGoneWithTheConnection twoWhoPointAreToldApart)
    # And where nothing goes directly, through a relay server (#797)
    add_test(NAME loader_session_internet_relay COMMAND tst_loader_session
        aRelayWhereNothingElseGoesThrough aRelayIsNotAmongTheSharedFiles)
    add_test(NAME loader_session_internet_notes COMMAND tst_loader_session
        notesGoBothWays theLaterOfTwoChangesWins whoComesLaterGetsTheNotes aNoteThatIsWrittenOutlivesTheConnection
        whoProvesNothingHasNoNotes theNotesAreThoseOfTheSharedSandbox aSceneHasNoMoreNotesThanItMay)
    # And a large CAD file, which comes ready to draw (#856)
    add_test(NAME loader_session_internet_cad COMMAND tst_loader_session
        aWholePlant aModelForWhoComesBeforeTheScene smallCadFilesAreAsTheyWere aModelThatIsTooLargeIsSaidToBoth)
    set_tests_properties(loader_session_internet loader_session_internet_people loader_session_internet_notes
                         loader_session_internet_cad
                         loader_session_internet_relay loader_session_internet_away PROPERTIES
        LABELS "network;integration;plugins/clay_network;tools/session"
        ENVIRONMENT "CLAY_SESSION_TEST_OVER=internet;QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1;QT_FORCE_STDERR_LOGGING=1"
        PROCESSORS 3
        TIMEOUT 240
    )
endif()
# The others are in the picture, with the platform's own graphics
add_test(NAME loader_session_drawn COMMAND tst_loader_session theOtherIsDrawn aWholeBuilding aWholePlant
    aBeamFromAHeadset aBeamFromAWindow aNoteByMouseAndKeyboard)
set_tests_properties(loader_session_drawn PROPERTIES
    LABELS "network;integration;render;plugins/clay_network;examples/xr-hall"
    ENVIRONMENT "CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1;QT_FORCE_STDERR_LOGGING=1"
    PROCESSORS 3
    TIMEOUT 180
)

# --- Talking to an agent (#761) at the real window, with a sandbox that is
# loaded again: scripted services, a file in place of the microphone, playback at
# volume 0. In bin/, for Clayground.Sound: the module's libraries are there, and
# Windows looks for them beside the program (#785) ---
if(TARGET clayagent_scripted)
    add_executable(tst_agent_mode
        tst_agent_mode.cpp
        ../agentmode.cpp
        ../agentmode.h
        ../agentmouse.cpp
        ../agentmouse.h
        ../agentcarry.cpp
        ../agentcarry.h
        ../agentglide.cpp
        ../agentglide.h
        ../agentoutcome.cpp
        ../agentoutcome.h
        ../agentpicture.cpp
        ../agentpicture.h
        ../agentplace.cpp
        ../agentplace.h
        ../agentpresence.cpp
        ../agentpresence.h
        ../agentstay.cpp
        ../agentstay.h
        ../agentview.cpp
        ../agentview.h
        ../clayannotationstore.cpp
        ../clayannotationstore.h
        ../clayinspector.cpp
        ../clayinspector.h
        ../claycontrols.cpp
        ../claycontrols.h
        ../clayliveloader.cpp
        ../clayliveloader.h
        ../hotreloadcontainer.cpp
        ../hotreloadcontainer.h
        ../mainwindow.cpp
        ../mainwindow.h
        ../retroeffect.cpp
        ../retroeffect.h
        ../notecard.cpp
        ../notecard.h
        ../sessionmode.cpp
        ../sessionmode.h
        ../sessionpage.cpp
        ../sessionpage.h
        ../talkkey.cpp
        ../talkkey.h
        ../viewplace.cpp
        ../viewplace.h
        ../xrmode.cpp
        ../xrmode.h
        ../qmlres.qrc
    )
    set_target_properties(tst_agent_mode PROPERTIES AUTOMOC ON AUTORCC ON)
    target_compile_definitions(tst_agent_mode PRIVATE CLAY_LOADER_VERSION="${CLAYGROUND_PROJECT_VERSION}")
    target_include_directories(tst_agent_mode PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
    target_link_libraries(tst_agent_mode PRIVATE
        claytoolscommon
        clayscene
        claysession
        clayagent
        clayagent_scripted
        Qt6::Core
        Qt6::Test
        Qt6::Quick
        Qt6::Qml
        Qt6::QuickControls2
        Qt6::QuickWidgets
        Qt6::Widgets
    )
    add_dependencies(tst_agent_mode clay_qml_modules)
    add_test(NAME loader_agent COMMAND tst_agent_mode)
    # Where the character stands goes by what is drawn, so once in a real window
    add_test(NAME loader_agent_render COMMAND tst_agent_mode onScreenItStandsWhereItIsSeen
        onScreenItStandsBesideATable onScreenItIsPutWhereItIsSeen)
    set_tests_properties(loader_agent_render PROPERTIES
        LABELS "integration;render;tools/agent"
        ENVIRONMENT "CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        PROCESSORS 2
        TIMEOUT 120
    )
    # Pictures for the agent (#798): what is in them, and that nobody sees them taken
    add_test(NAME loader_agent_pictures COMMAND tst_agent_mode onScreenAPictureFromAPlace onScreenTheirOwnViewStays
        onScreenWhatAHeadsetSees onScreenATextureIsRead aPictureAfterAChange)
    # And the exact place they point at (#800), which needs what was drawn as well
    add_test(NAME loader_agent_place COMMAND tst_agent_mode onScreenThePlaceTheyPointAt)
    add_test(NAME loader_agent_pictures_opengl COMMAND tst_agent_mode onScreenATextureIsRead)
    set_tests_properties(loader_agent_pictures loader_agent_place loader_agent_pictures_opengl PROPERTIES
        LABELS "integration;render;tools/agent"
        ENVIRONMENT "CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        PROCESSORS 2
        TIMEOUT 120
    )
    set_property(TEST loader_agent_pictures_opengl APPEND PROPERTY ENVIRONMENT "QSG_RHI_BACKEND=opengl")
    set_tests_properties(loader_agent PROPERTIES
        LABELS "integration;tools/agent;plugins/clay_sound"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1"
        # Three minutes on a quiet machine: what its body does takes as long as it takes
        TIMEOUT 450
    )
endif()

# --- What the agent's service is told after a change (#799), at the same window ---
if(TARGET clayagent_scripted)
    get_target_property(_loader_sources tst_agent_mode SOURCES)
    list(REMOVE_ITEM _loader_sources tst_agent_mode.cpp)
    add_executable(tst_agent_outcome tst_agent_outcome.cpp ${_loader_sources})
    set_target_properties(tst_agent_outcome PROPERTIES AUTOMOC ON AUTORCC ON)
    target_compile_definitions(tst_agent_outcome PRIVATE
        ROOM_DIR="${CMAKE_SOURCE_DIR}/examples/empty-room"
        CLAY_LOADER_VERSION="${CLAYGROUND_PROJECT_VERSION}"
    )
    target_include_directories(tst_agent_outcome PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
    target_link_libraries(tst_agent_outcome PRIVATE
        claytoolscommon
        clayscene
        claysession
        clayagent
        clayagent_scripted
        Qt6::Core
        Qt6::Test
        Qt6::Quick
        Qt6::Qml
        Qt6::QuickControls2
        Qt6::QuickWidgets
        Qt6::Widgets
    )
    add_dependencies(tst_agent_outcome clay_qml_modules)
    # Two, so that neither is long: when it is told and what is new, and the rest
    add_test(NAME loader_agent_outcomes COMMAND tst_agent_outcome
        aMessageIsRead whoseMessageItIs whatIsOld loadedOrNot whatShowsWhileItRuns whatWasThereBefore
        theSceneBeforeIsNotHeard rightAfterItIsLoaded whatShowsLater aSceneThatIsNeverQuiet aFolderWithASpace whatQtSaysWhileItReads
        whatQtSaysOfOneThatDoesNotLoad whatQtSaysOfTheSceneBefore)
    add_test(NAME loader_agent_outcomes_more COMMAND tst_agent_outcome
        whatQtSaysOfAPartThatComesLater severalChangesHaveOneOutcome aNewFileHidesNothing saidWhenItIsLoadedAlready aSaveOfTheirOwn anotherSandbox
        aServiceThatKnowsNothingOfIt howManyPictures howManyPicturesInAHeadset onlyTheHostsHeadsetIsAsked theEmptyRoom)
    set_tests_properties(loader_agent_outcomes loader_agent_outcomes_more PROPERTIES
        LABELS "integration;tools/agent;examples/empty-room"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1"
        TIMEOUT 180
    )
endif()

# --- An agent in a session (#762): the window with --share --agent, and two guests
# in processes of their own, one of them Clayground Live with its real stage. As
# the two tests above, and only with Qt's VR module ---
if(TARGET clayagent_scripted AND TARGET ClayXr)
    set(_live ${CMAKE_SOURCE_DIR}/tools/xr-live)
    get_target_property(_loader_sources tst_agent_mode SOURCES)
    list(REMOVE_ITEM _loader_sources tst_agent_mode.cpp)
    add_executable(tst_session_agent
        tst_session_agent.cpp
        linesin.cpp
        linesin.h
        ${_loader_sources}
        ${_live}/joining.cpp
        ${_live}/joining.h
        ${_live}/livescene.cpp
        ${_live}/livescene.h
    )
    set_target_properties(tst_session_agent PROPERTIES AUTOMOC ON AUTORCC ON)
    target_compile_definitions(tst_session_agent PRIVATE
        XR_LIVE_DIR="${_live}"
        CLAY_LOADER_VERSION="${CLAYGROUND_PROJECT_VERSION}"
    )
    target_include_directories(tst_session_agent PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/.. ${_live})
    target_link_libraries(tst_session_agent PRIVATE
        claytoolscommon
        clayscene
        claysession
        clayagent
        clayagent_scripted
        claysession_meeting
        Qt6::Core
        Qt6::Test
        Qt6::Quick
        Qt6::Qml
        Qt6::QuickControls2
        Qt6::QuickWidgets
        Qt6::Widgets
    )
    add_dependencies(tst_session_agent clay_qml_modules)
    # Seven, so that none is long: with an agent, its character, where it goes and is put, the language and
    # the web, how long its text is there, and what a session is without one
    add_test(NAME loader_session_agent COMMAND tst_session_agent
        askedInAHeadsetAndHeardByAll theQuestionSaysWhatTheHeadsetPointsAt aPictureOfWhatTheHeadsetSees
        whatCameOfAChangeInTheHeadset whatTheHeadsetCouldNotShowBefore aSaveCutsNothingOff onlyTheHostAsks
        theMarkStaysWithTheHeadset theAgentGoesAndTheSessionStays)
    add_test(NAME loader_session_agent_character COMMAND tst_session_agent everybodySeesOneCharacter itComesAlongWithWhoAsks
        itComesAlongWhileTheAnswerGoesOn)
    add_test(NAME loader_session_agent_place COMMAND tst_session_agent theyLookAroundWhereTheyArrive theyTurnRoundBeforeAWall
        theyLookAtAMachineOnAWall)
    add_test(NAME loader_session_agent_moved COMMAND tst_session_agent theHandOfAHeadsetHasIt theirHeadsetPutsItElsewhere
        itIsPutDownWhenTheHeadsetGoes)
    add_test(NAME loader_session_agent_choices COMMAND tst_session_agent
        theLanguageOfTheHeadsetsScene theSceneIsSwitchedFromTheHeadset theSettingsFileIsAMatterOfTheHost everybodyReadsThatItSearches)
    add_test(NAME loader_session_agent_text COMMAND tst_session_agent
        aRefusalCanBeReadWhileTheAnswerGrows theTextComesAlong theTextGoesByItself eachClosesTheirOwnText theSameErrorIsReadAgain)
    add_test(NAME loader_session_no_agent COMMAND tst_session_agent twoHeadsetsWithoutAnAgent)
    # What is in the picture, with the platform's own graphics (#798)
    add_test(NAME loader_session_agent_drawn COMMAND tst_session_agent aPictureOfWhatTheHeadsetSees)
    set_tests_properties(loader_session_agent_drawn PROPERTIES
        LABELS "network;integration;render;tools/agent;tools/session"
        ENVIRONMENT "CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1;QT_FORCE_STDERR_LOGGING=1"
        PROCESSORS 3
        TIMEOUT 120
    )
    set_tests_properties(loader_session_agent loader_session_agent_character loader_session_agent_place loader_session_agent_moved loader_session_agent_choices loader_session_agent_text loader_session_no_agent PROPERTIES
        LABELS "network;integration;tools/agent;tools/xr-live;tools/session;plugins/clay_network;plugins/clay_sound;plugins/clay_xr"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1;QT_FORCE_STDERR_LOGGING=1"
        PROCESSORS 3
        TIMEOUT 240
    )
    # The voice of the agent and the question from the headset over the internet (#796)
    add_test(NAME loader_session_agent_internet COMMAND tst_session_agent
        askedInAHeadsetAndHeardByAll theQuestionSaysWhatTheHeadsetPointsAt)
    set_tests_properties(loader_session_agent_internet PROPERTIES
        LABELS "network;integration;tools/agent;tools/xr-live;tools/session;plugins/clay_network;plugins/clay_sound;plugins/clay_xr"
        ENVIRONMENT "CLAY_SESSION_TEST_OVER=internet;QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1;QT_FORCE_STDERR_LOGGING=1"
        PROCESSORS 3
        TIMEOUT 240
    )
endif()

# --- The headset mode (#700), with a stand-in for the headset: it lies beside
# the binary, where the loader looks for Clayground.Xr ---
add_executable(tst_xrmode
    tst_xrmode.cpp
    ../hotreloadcontainer.cpp
    ../hotreloadcontainer.h
    ../xrmode.cpp
    ../xrmode.h
)
set_target_properties(tst_xrmode PROPERTIES
    AUTOMOC ON
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/xrmode
)
target_include_directories(tst_xrmode PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(tst_xrmode PRIVATE
    clayscene
    Qt6::Core
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickWidgets
    Qt6::Widgets
)
add_custom_command(TARGET tst_xrmode POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/xr/Clayground $<TARGET_FILE_DIR:tst_xrmode>/qml/Clayground
)
add_test(NAME loader_xr_mode COMMAND tst_xrmode)
set_tests_properties(loader_xr_mode PROPERTIES
    LABELS "inspector;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 60
)

# --- Pictures for the agent while the scene is in the headset (#798). Drawn, with
# another stand-in, which holds the scene as the real stage does ---
find_package(Qt6 COMPONENTS Quick3D QUIET)
if(TARGET Qt6::Quick3D)
    add_executable(tst_xrpicture
        tst_xrpicture.cpp
        ../agentcarry.cpp
        ../agentcarry.h
        ../agentglide.cpp
        ../agentglide.h
        ../agentoutcome.cpp
        ../agentoutcome.h
        ../agentpicture.cpp
        ../agentpicture.h
        ../agentplace.cpp
        ../agentplace.h
        ../agentpresence.cpp
        ../agentpresence.h
        ../agentstay.cpp
        ../agentstay.h
        ../agentview.cpp
        ../agentview.h
        ../hotreloadcontainer.cpp
        ../hotreloadcontainer.h
        ../xrmode.cpp
        ../xrmode.h
        ../qmlres.qrc
    )
    set_target_properties(tst_xrpicture PROPERTIES
        AUTOMOC ON
        AUTORCC ON
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/xrpicture
    )
    target_include_directories(tst_xrpicture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
    target_link_libraries(tst_xrpicture PRIVATE
        clayscene
        claysession
        clayagent
        Qt6::Core
        Qt6::Test
        Qt6::Quick
        Qt6::Qml
        Qt6::QuickWidgets
        Qt6::Widgets
    )
    add_custom_command(TARGET tst_xrpicture POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_CURRENT_SOURCE_DIR}/xr-drawn/Clayground $<TARGET_FILE_DIR:tst_xrpicture>/qml/Clayground
    )
    add_test(NAME loader_xr_picture COMMAND tst_xrpicture)
    set_tests_properties(loader_xr_picture PROPERTIES
        LABELS "integration;render;tools/agent;plugins/clay_xr"
        ENVIRONMENT "QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 60
    )
endif()

# --- Integration tests (launches clayliveloader, exercises file protocol) ---
add_executable(tst_inspector_dojo
    tst_inspector_dojo.cpp
)

set_target_properties(tst_inspector_dojo PROPERTIES AUTOMOC ON)

target_compile_definitions(tst_inspector_dojo PRIVATE
    SRCDIR="${CMAKE_CURRENT_SOURCE_DIR}"
    LOADER_BIN="$<TARGET_FILE:clayliveloader>"
)

target_link_libraries(tst_inspector_dojo PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME inspector_dojo COMMAND tst_inspector_dojo)
# It also checks that --lab-src takes Clayground.Lab from plugins/clay_lab
# (#570), so a kernel change runs it (verify.sh, #384).
set_tests_properties(inspector_dojo PROPERTIES
    LABELS "inspector;integration;plugins/clay_lab"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 60
)

# --- Crew Gym (drives the full protocol v2 through the file interface) ---
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME crew_gym
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gym/run_gym.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(crew_gym PROPERTIES
        LABELS "inspector;integration;gym"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 180
    )

    # --xr without a VR runtime shows the sandbox in its window and reloads it,
    # with one line of reason; without --xr nothing of it is there (#700).
    add_test(NAME loader_xr_window
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/xr/run_xr_window_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_xr_window PROPERTIES
        LABELS "inspector;integration;plugins/clay_xr"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 120
        PROCESSORS 3
    )

    # 50 reloads of one lab, each sent as soon as the last is the root: the
    # loader died within a handful (#565). It reads a lab and its kits, so a
    # change under labs/ runs it too.
    add_test(NAME loader_reloads
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
                --lab ${CMAKE_SOURCE_DIR}/labs/hydraulics-101
                --reloads 50
    )
    set_tests_properties(loader_reloads PROPERTIES
        LABELS "inspector;integration;labs"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1"
        TIMEOUT 180
    )

    # A reload of a lab whose model offers state restores it from the
    # snapshot its viewState() carries instead of replaying the clock (#568):
    # at 60 sim seconds the reloaded root holds the same snapshot and runs on
    # like the outgoing one, and the reload is timed (about 0.1 s; the replay
    # of the same 60 s of sensor-fusion-101 took 3 to 5 s). It reads a lab
    # and its kits, so a change under labs/ runs it too.
    foreach(_snap_lab sensor-fusion-101 hydraulics-101)
        add_test(NAME loader_snapshot_reload_${_snap_lab}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_snapshot_reload_test.py
                    --loader $<TARGET_FILE:clayliveloader>
                    --lab ${CMAKE_SOURCE_DIR}/labs/${_snap_lab}
        )
        set_tests_properties(loader_snapshot_reload_${_snap_lab} PROPERTIES
            LABELS "inspector;integration;labs;plugins/clay_lab"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1"
            TIMEOUT 180
        )
    endforeach()

    # A reload keeps the running lesson at its step and the selected part, the
    # loader says when that view is back (state.json viewRestore, after
    # "ready"), and a loader killed and started again with --restore-view
    # comes back to the same place from the view it saved (#569). It reads a
    # lab and its kits, so a change under labs/ runs it too.
    add_test(NAME loader_view_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_view_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
                --lab ${CMAKE_SOURCE_DIR}/labs/electronics-101
    )
    set_tests_properties(loader_view_reload PROPERTIES
        LABELS "inspector;integration;labs;plugins/clay_lab"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1"
        TIMEOUT 180
    )

    # A loader kept running carries no state from one question to the next
    # when the reload asks to start fresh: the scenario it names, sim time 0,
    # declared parameters, and two such runs of 600 steps write the same
    # bytes (#566). It reads a lab and its kits, so a change under labs/ runs
    # it too.
    add_test(NAME loader_fresh_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_fresh_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
                --lab ${CMAKE_SOURCE_DIR}/labs/sensor-fusion-101
    )
    set_tests_properties(loader_fresh_reload PROPERTIES
        LABELS "inspector;integration;labs"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1"
        TIMEOUT 180
    )

    # A physics sandbox that hands its bodies over by hand through
    # viewState()/applyViewState() comes back after a reload with every body
    # in place and at its velocity, also the ones the game spawned; three
    # restores of one state step to the same positions; 200 bodies are
    # timed (#646). It runs a ClayWorld2d and qml-box2d bodies, so a change
    # to either plugin runs it too.
    add_test(NAME loader_physics_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_physics_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_physics_reload PROPERTIES
        LABELS "inspector;integration;plugins/clay_world;plugins/clay_physics"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # A sandbox whose root has no viewState() keeps what it declares in
    # SceneState parts across a reload, an edit of its file and a restart,
    # also enemies created again inside a part's load and after it; a fresh
    # reload starts without any of it (#647). The parts and the singleton
    # that collects them are Clayground.Common, so a change there runs it.
    add_test(NAME loader_scene_state_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_scene_state_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_scene_state_reload PROPERTIES
        LABELS "inspector;integration;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # A lab scene keeps the SceneState parts it declares across a reload and
    # an edit of its file: a lab's root carries its own view state, and
    # Lab.viewState() carries the parts in it; a root whose viewState()
    # leaves a part out gets it named in the loader's log once (#656). The
    # Lab is Clayground.Lab, the parts Clayground.Common.
    add_test(NAME loader_lab_scene_state
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_lab_scene_state_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_lab_scene_state PROPERTIES
        LABELS "inspector;integration;plugins/clay_lab;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 120
    )

    # A ClayWorld2d keeps its named moving entities across a reload and an
    # edit of the sandbox file - within 1 px, at their velocity - for a scene
    # declared in QML and one loaded from an SVG map, with no viewState() in
    # the root; Clayground.restoring holds until the first step, so a sensor
    # does not count the contacts that begin again; a restart with
    # --restore-view brings them back too (#648). The world part is
    # Clayground.World, restoring is Clayground.Common, the bodies are
    # Clayground.Physics: a change to any of them runs it.
    add_test(NAME loader_world2d_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_world2d_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_world2d_reload PROPERTIES
        LABELS "inspector;integration;plugins/clay_world;plugins/clay_physics;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # A ClayWorld2d told to keep its entities by another property than
    # objectName (entityKey) puts back enemies that share one objectName, by
    # that key; an entity with keepState: false starts where its code puts
    # it; a saved state no entity takes is dropped after stateWaitMs, the
    # world then watches no entity, and one spawned later under the old key
    # starts at its own place without raising Clayground.restoring (#657).
    add_test(NAME loader_world2d_keys
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_world2d_keys_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_world2d_keys PROPERTIES
        LABELS "inspector;integration;plugins/clay_world;plugins/clay_physics;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # A ClayWorld3d keeps its named dynamic and kinematic bodies and its
    # character controller across a reload and an edit of the sandbox file -
    # within 1 cm and 1 degree, a dynamic body within 5 % of its speed - for
    # a scene declared in QML and one loaded from an SVG map, a ball the game
    # creates a turn after the restore too; a static body stands where the
    # code puts it (#661). The world part is Clayground.World, restoring is
    # Clayground.Common: a change to either runs it.
    add_test(NAME loader_world3d_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_world3d_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_world3d_reload PROPERTIES
        LABELS "inspector;integration;plugins/clay_world;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # The cameras of a 3D scene look where they looked after a reload, an
    # edit of the file and a restart: a ClayWorld3d's free camera, an
    # OrbitCamera3D with a stateName and a PerspectiveCamera kept by the
    # manual's part; one without starts fresh (#662). The camera part is
    # Clayground.World and Clayground.Canvas3D, restoring is Clayground.Common.
    add_test(NAME loader_camera3d_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_camera3d_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_camera3d_reload PROPERTIES
        LABELS "inspector;integration;plugins/clay_world;plugins/clay_canvas3d;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 120
    )

    # The neoncity example keeps its camera and its toggles through two
    # SceneState parts, no viewState() (#662). It reads examples/neoncity
    # outside its command, so it carries that label by hand.
    add_test(NAME loader_neoncity_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_neoncity_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
                --example ${CMAKE_SOURCE_DIR}/examples/neoncity
    )
    set_tests_properties(loader_neoncity_reload PROPERTIES
        LABELS "inspector;integration;examples/neoncity;plugins/clay_canvas3d;plugins/clay_common"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # A folder outside the sandbox's own, given to --watch, reloads the
    # sandbox in the same process when a file is written into it or changed
    # there; a .DS_Store in it, a file in a folder not watched and a file
    # added in a sandbox's own folder, with one --sbx or two, do not (#461).
    add_test(NAME loader_watch_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_watch_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_watch_reload PROPERTIES
        LABELS "inspector;integration"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 120
    )

    # Git changes to a branch without one of the sandbox's folders and back
    # while the loader watches it: Windows deletes no folder that is held open
    # without sharing it (#785).
    add_test(NAME loader_git_switch
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_git_switch_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_git_switch PROPERTIES
        LABELS "inspector;integration"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        SKIP_RETURN_CODE 77
        TIMEOUT 180
    )

    # A reload opens no file outside the sandbox's folder and the store (#783).
    add_test(NAME loader_reload_files
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_reload_files_test.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(loader_reload_files PROPERTIES
        LABELS "inspector;integration"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 120
    )

    # A sandbox in a folder with an umlaut in its path loads, shows its SVG
    # pictures, and the log of the loader and of the dojo has the path (#783).
    # Windows is where it did none of the last two.
    add_test(NAME loader_umlaut_path
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_umlaut_path_test.py
                --loader $<TARGET_FILE:clayliveloader> --dojo $<TARGET_FILE:claydojo>
    )
    set_tests_properties(loader_umlaut_path PROPERTIES
        LABELS "inspector;integration;tools/dojo;plugins/clay_svg"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 120
    )

    # A CadFile whose source is a .dwg outside the sandbox's folder shows it,
    # converted by the program CLAY_DWG_CONVERTER names - a stand-in script
    # here - into the sandbox's .clay/cad/; saving the .dwg again, in place or
    # by moving a new file over it, converts and reloads it in the same
    # process; a reload without a change converts nothing; a failing
    # converter, a missing setting and a program the sandbox brings are
    # reported where QML errors show (#665). It reads the drawings of
    # Clayground.Cad's tests.
    add_test(NAME loader_dwg_reload
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_dwg_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
                --data ${CMAKE_SOURCE_DIR}/plugins/clay_cad/tests/data
    )
    set_tests_properties(loader_dwg_reload PROPERTIES
        LABELS "inspector;integration;plugins/clay_cad"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        TIMEOUT 180
    )

    # The same with LibreDWG: a .dwg that dxf2dwg makes of dwg-source.dxf is
    # converted by dwg2dxf and shows the DXF's meshes in a CadView3D (#665).
    # Skipped where either program is not on the PATH - CI installs neither.
    add_test(NAME loader_dwg_real
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_dwg_reload_test.py
                --loader $<TARGET_FILE:clayliveloader>
                --data ${CMAKE_SOURCE_DIR}/plugins/clay_cad/tests/data
                --real
    )
    set_tests_properties(loader_dwg_real PROPERTIES
        LABELS "inspector;integration;plugins/clay_cad;plugins/clay_cad3d"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
        SKIP_RETURN_CODE 77
        TIMEOUT 120
    )

    # The scene saved as a CAD file by the inspector's saveCad: with its parts, as a
    # DXF and through a stand-in for a converter as a DWG, and every reason not
    # to (#857). The second makes the DWG with LibreDWG and is skipped without.
    foreach(_how "" _real)
        set(_real_arg)
        if(_how)
            set(_real_arg --real)
        endif()
        add_test(NAME loader_cad_save${_how}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/reload/run_cad_save_test.py
                    --loader $<TARGET_FILE:clayliveloader> ${_real_arg}
        )
        set_tests_properties(loader_cad_save${_how} PROPERTIES
            LABELS "inspector;integration;plugins/clay_cad;plugins/clay_cad3d"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
            SKIP_RETURN_CODE 77
            TIMEOUT 120
        )
    endforeach()

    # What the agent can look up (#801): the loader hands each page to a service
    # that asks for it, and then loads every example in them. The labels are
    # what the pages describe, so that a change to one of them runs it.
    # dojo-package.yml runs it on the packaged Dojo.
    if(TARGET clayagent_scripted)
        add_test(NAME loader_agent_reference
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_agent_reference_test.py
                    --loader $<TARGET_FILE:clayliveloader>
        )
        set_tests_properties(loader_agent_reference PROPERTIES
            LABELS "integration;tools/agent;plugins/clay_behavior;plugins/clay_canvas;plugins/clay_canvas3d;plugins/clay_character3d;plugins/clay_common;plugins/clay_gamecontroller;plugins/clay_lab;plugins/clay_physics;plugins/clay_sound;plugins/clay_storage;plugins/clay_world"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_SOUND_MUTE=1;QT_DISABLE_SHADER_DISK_CACHE=1"
            PROCESSORS 2
            TIMEOUT 180
        )
    endif()
endif()
