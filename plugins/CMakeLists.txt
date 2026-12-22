cmake_minimum_required(VERSION 3.16)
project (plugins)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

add_subdirectory (clay_common)
add_subdirectory (clay_text)

add_subdirectory (clay_canvas)
add_subdirectory (clay_canvas3d)
add_subdirectory (clay_character3d)
add_subdirectory (clay_gamecontroller)
add_subdirectory (clay_sound)
add_subdirectory (clay_storage)
add_subdirectory (clay_svg)
add_subdirectory (clay_cad)
add_subdirectory (clay_cad3d)

# clay_xr: a scene in a VR headset. Needs Qt Quick 3D Xr, which not every Qt
# kit has; without it everything else builds as before (#672).
option(CLAYGROUND_WITH_XR "Build Clayground.Xr when Qt has its VR module" ON)
if (CLAYGROUND_WITH_XR)
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS Quick3DXr)
endif()
if (CLAYGROUND_WITH_XR AND TARGET Qt6::Quick3DXr)
    add_subdirectory (clay_xr)
else()
    message(STATUS "Clayground: clay_xr is not built, Qt Quick 3D Xr is missing or switched off (#672)")
endif()

# clay_network: WebRTC/PeerJS on WASM, TCP/UDP on native. Not on iOS yet:
# libdatachannel needs an OpenSSL, and a Mac has none built for iOS (#476).
# Nor for Android, where every app links every plugin, so its absence would
# stop them all (#672); two people in one VR scene (#702) will need it.
if (IOS)
    message(STATUS "Clayground: clay_network is not part of iOS builds yet (#476)")
elseif (ANDROID)
    message(STATUS "Clayground: clay_network is not part of Android builds yet (#702)")
else()
    add_subdirectory (clay_network)
endif()

add_subdirectory (clay_algorithm)
add_subdirectory (clay_physics)
add_subdirectory (clay_world)
add_subdirectory (clay_behavior)

# Lab: experiment kernel for Clayground Labs
add_subdirectory (clay_lab)

# AI plugin: LLM, STT, TTS. Not on iOS yet: under the Xcode generator
# llama.cpp's ggml-metal .m files compile as plain C and fail (#475). Not on
# Android either: every app there would carry llama.cpp, used or not (#672).
if (IOS)
    message(STATUS "Clayground: clay_ai is not part of iOS builds yet (#475)")
elseif (ANDROID)
    message(STATUS "Clayground: clay_ai is not part of Android builds (#672)")
else()
    add_subdirectory (clay_ai)
endif()

# Platform-specific plugins
if (IOS)
    add_subdirectory (clay_ios)
endif()
