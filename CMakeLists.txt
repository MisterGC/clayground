# (c) Clayground Contributors - MIT License, see "LICENSE" file

# ===============
# PROJECT BASICS
# ===============

# Before project(): it sets the policies project() itself runs under, and
# CMake warns when the top-level project() comes first. 3.20 also brings
# CMP0048 NEW, which VERSION in project() needs.
set(CLAY_CMAKE_MIN_VERSION 3.20 CACHE INTERNAL "")
cmake_minimum_required(VERSION ${CLAY_CMAKE_MIN_VERSION})

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VERSION_CONTENT)
string(STRIP "${VERSION_CONTENT}" CLAYGROUND_VERSION)

project (Clayground
         VERSION ${CLAYGROUND_VERSION}
         DESCRIPTION "Qt-based set of tools, plugins and libs for rapid app development."
         HOMEPAGE_URL "https://github.com/MisterGC/clayground"
         LANGUAGES CXX)

# SDL3, linked statically into Clayground.GameController for physical pads
# (#82), compiles Objective-C on Apple. CMake wants a language enabled in the
# highest directory whose targets compile it or link it; SDL enables it only
# in its own, below the plugin that links it. A game that adds Clayground with
# add_subdirectory() failed to generate ("Missing variable
# CMAKE_OBJC_COMPILE_OBJECT") until it enabled OBJC itself.
if(APPLE)
    enable_language(OBJC)
endif()

# Initializes global context that Clayground relies on
# Must be after project() so platform detection (EMSCRIPTEN, etc.) works
include("${CMAKE_CURRENT_LIST_DIR}/cmake/clayinit.cmake")

# A game that pulls Clayground in with add_subdirectory() calls include(clayapp)
# next; what clayinit set lives only in this directory's scope, so it is handed
# up. Without the module path that include fails and clay_app() is unknown;
# without the output dirs the game's executable lands in the build root, where
# the directory of its own QML module (named like the executable) already is -
# the link fails with "cannot open output file: Is a directory" - and it would
# not sit next to bin/qml, where the Clayground plugins are.
if(NOT PROJECT_IS_TOP_LEVEL)
    set(CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH}" PARENT_SCOPE)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY}" PARENT_SCOPE)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}" PARENT_SCOPE)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}" PARENT_SCOPE)
endif()

include(claycommon)
include(clayplugin)
# Before the first target: it sets the compiler launcher (#385)
include(claybuildcache)

set(CLAYGROUND_PROJECT_NAME "${CMAKE_PROJECT_NAME}" CACHE INTERNAL "")
set(CLAYGROUND_PROJECT_VERSION "${CMAKE_PROJECT_VERSION}" CACHE INTERNAL "")

# Ensure that all Qt tools are available on root
# level (needed for Qt >= 6.8.0)
find_package(Qt6 COMPONENTS Core Qml REQUIRED)

enable_testing()
init_static_plugin_cfg()


# ==========================
# USER OPTIONS
# ==========================

option(CLAYGROUND_WITH_TOOLS "Include Clayground tools e.g. dojo" ON)
option(CLAYGROUND_WITH_EXAMPLES "Include Clayground examples" ON)
option(CLAY_BUILD_WEBSITE "Build website with WASM demos (requires WASM target)" OFF)
option(CLAY_BUILD_DOCS "Build API documentation using QDoc" OFF)

# Include website module early so clay_website_register_demo() is available
# Prerequisites are checked and target is created at the end
if(CLAY_BUILD_WEBSITE)
    include(claywebsite)
    clay_website_check_prerequisites()
endif()

# Include documentation module for API reference generation
# Also included when building website (docs are auto-generated)
if(CLAY_BUILD_DOCS OR CLAY_BUILD_WEBSITE)
    include(claydoc)
    clay_docs()
endif()


# ===================
# BASIC REQUIREMENTS
# ===================

set(CLAY_CXX_STANDARD 17 CACHE INTERNAL "")
clay_check_cxx_requirements(MIN_CXX_STANDARD ${CLAY_CXX_STANDARD})

set(CLAY_QT_MIN_VERSION 6.10.0 CACHE INTERNAL "")
clay_check_qt_requirements(MIN_VERSION ${CLAY_QT_MIN_VERSION})


# =============
# DEPENDENCIES
# =============

add_subdirectory (thirdparty/qml-box2d)
if (TARGET Box2Dplugin)
    extend_static_plugin_cfg("Box2Dplugin" "Box2DPlugin")
endif()
# Box2D is no clay_plugin, so it joins the modules an app waits for by hand:
# Clayground.Physics imports it, and a build of one app or its package
# (clay_app_package) copied bin/qml without it (#380, as Svg in #381).
if (TARGET Box2D)
    clay_join_qml_modules(Box2D)
endif()
add_subdirectory (thirdparty/simple-svg-writer)
add_subdirectory (thirdparty/csv-parser)
add_subdirectory (thirdparty/earcut)
# What a package has to bring along with them (clay_app, clay_app_package).
# mio and Box2D are inside the two others; mio's licence is at the top of it.
set_property(GLOBAL APPEND PROPERTY CLAY_LICENSE_TEXTS
    "Clayground|${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
    "qml-box2d|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/qml-box2d/COPYING"
    "Box2D|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/qml-box2d/thirdparty/Box2D/License.txt"
    "simple-svg-writer|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/simple-svg-writer/LICENSE"
    "csv-parser|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/csv-parser/csv-parser/LICENSE"
    "mio|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/csv-parser/csv-parser/include/external/mio.hpp"
    "earcut|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/earcut/LICENSE"
    "jsonata|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/jsonata/LICENSE"
    "Caveat|${CMAKE_CURRENT_SOURCE_DIR}/plugins/clay_canvas/fonts/Caveat-OFL.txt")


# ============================
# PLUGINS, TOOLS AND EXAMPLES
# ============================

add_subdirectory (plugins)

if(CLAYGROUND_WITH_TOOLS)
    if(NOT (ANDROID OR IOS OR EMSCRIPTEN))
        add_subdirectory (tools)
    elseif(ANDROID AND TARGET ClayXr AND PROJECT_IS_TOP_LEVEL)
        # What quest-run --sbx installs on the headset (#676). A game that
        # pulls Clayground in gets no part of it.
        add_subdirectory (tools/scene)
        add_subdirectory (tools/session)
        add_subdirectory (tools/xr-live)
    endif()
endif()

if(CLAYGROUND_WITH_EXAMPLES)
    add_subdirectory (examples)
endif()

# Builds nothing - it registers the kits' node suites (#199) and one
# lab_check_<lab> gate per lab (#208) with CTest. After tools/, because both
# gates run clayliveloader and clayrender.
add_subdirectory (labs)


# ================
# WEBSITE BUILD
# ================

# The Clayground Web Runtime (webdojo target, ships as clayground.*) builds
# for every WASM build - it must not require the website toolchain (Jekyll).
# (tools/ is excluded from WASM, so we add webdojo separately)
if(EMSCRIPTEN)
    # The scene layer is deliberately widget-free so the web runtime can adopt
    # it (issue #173). Building it here keeps that honest: a QtWidgets
    # dependency or an emscripten breakage fails the WASM build immediately,
    # instead of the day someone actually wires it into the webdojo.
    add_subdirectory(tools/scene)
    add_subdirectory(tools/webdojo)
endif()

if(EMSCRIPTEN AND CLAY_BUILD_WEBSITE)
    # Register webdojo examples - copied from source locations at build time
    # Auto-detects file vs directory, enabling multi-file examples with relative imports

    # Plugin demos (from demo/ subdirectories)
    clay_website_register_webdojo_example(plugins/clay_canvas/demo canvas "Canvas")
    clay_website_register_webdojo_example(plugins/clay_canvas3d/demo canvas3d "Canvas3D")
    clay_website_register_webdojo_example(plugins/clay_text/demo text "Text")
    clay_website_register_webdojo_example(plugins/clay_sound/demo sound "Sound")
    clay_website_register_webdojo_example(plugins/clay_gamecontroller/demo gamecontroller "GameController")
    clay_website_register_webdojo_example(plugins/clay_network/demo network "Network")
    clay_website_register_webdojo_example(plugins/clay_ai/demo ai "Ai")
    # Character3D's demo IS the character-101 lab (#240), so the gallery entry
    # carries two directories: the lab, and the kit it loads its scenes from by
    # relative path. Copied under the entry in the shape "../kits/character"
    # resolves in, so the same file runs from the checkout and from the dojo.
    clay_website_register_webdojo_tree(character3d "Character3D"
        "character-101/Sandbox.qml"
        "labs/character-101|character-101"
        "labs/kits/character|kits/character")

    # Full examples (entire directories copied for relative imports)
    clay_website_register_webdojo_example(examples/voxelworld voxelworld "Voxel World")
    clay_website_register_webdojo_example(examples/visualfx visualfx "Visual FX")

    # Labs are published as a payload rather than a gallery entry - they launch
    # full-screen from their own page. The whole tree goes across because a lab
    # imports its kit by relative path; over HTTP that directory import needs
    # the qmldir in labs/kits/<kit>/, since a directory cannot be listed
    # remotely. The runtime still fetches only what the launched lab imports.
    # character-101 and its kit are excluded: they are published as the dojo's
    # Character3D demo above, not as a lab sample (#242).
    clay_website_register_lab(labs
        EXCLUDE character-101 kits/character)

    # Source files in webdojo-examples (not copied, just registered)
    clay_website_register_webdojo_example(docs/webdojo-examples/welcome welcome "welcome")
    clay_website_register_webdojo_example(docs/webdojo-examples/platform platform "Platform Detection")
    clay_website_register_webdojo_example(docs/webdojo-examples/empty empty "empty")
endif()

# Create website target after all demos are registered
if(CLAY_BUILD_WEBSITE)
    clay_website_create_target()
endif()

# ==================
# TEST LABELS
# ==================

# Last, when every test is registered: each gets a label naming the plugin or
# tool it tests, which is what verify.sh selects by, and a settings store of
# its own, so tests running in parallel do not share one (#384).
include(claytest)
clay_label_tests_by_component("${CMAKE_CURRENT_SOURCE_DIR}")
clay_isolate_test_storage("${CMAKE_CURRENT_SOURCE_DIR}")
