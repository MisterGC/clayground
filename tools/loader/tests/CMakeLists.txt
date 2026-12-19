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
    ../retroeffect.cpp
    ../retroeffect.h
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
    Qt6::Core
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::QuickWidgets
    Qt6::Sql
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
endif()
