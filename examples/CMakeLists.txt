cmake_minimum_required(VERSION 3.16)
project (examples)

add_subdirectory (cad)
add_subdirectory (gamecontroller)
add_subdirectory (gui)
add_subdirectory (locomotion)
add_subdirectory (neoncity)
add_subdirectory (platformer)
add_subdirectory (visualfx)
add_subdirectory (void)
add_subdirectory (voxelworld)

# topdown uses clay_network: not built for WASM, and iOS and Android builds
# lack the plugin (#476, #672)
if (NOT (EMSCRIPTEN OR IOS OR ANDROID))
    add_subdirectory (topdown)
endif()

# A room and a CAD file for a VR headset; there only where Clayground.Xr is
# (#672, #674)
if (TARGET ClayXr)
    add_subdirectory (xr-cad)
    add_subdirectory (xr-room)
endif()

# pluginlive requires desktop features
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    add_subdirectory (pluginlive)
endif()
