cmake_minimum_required(VERSION 3.16)
project (examples)

add_subdirectory (cad)
add_subdirectory (empty-room)
add_subdirectory (gamecontroller)
add_subdirectory (gui)
add_subdirectory (locomotion)
add_subdirectory (neoncity)
add_subdirectory (platformer)
add_subdirectory (visualfx)
add_subdirectory (void)
add_subdirectory (voxelworld)

# topdown uses clay_network: not built for WASM, and iOS builds lack the
# plugin (#476)
if (NOT (EMSCRIPTEN OR IOS))
    add_subdirectory (topdown)
endif()

# A room, a CAD file, a plant, a meeting, a hall and a voice for a VR headset;
# there only where Clayground.Xr is (#672, #674, #856, #702, #736, #760)
if (TARGET ClayXr)
    add_subdirectory (cad-plant)
    add_subdirectory (xr-cad)
    add_subdirectory (xr-hall)
    if (TARGET ClayNetwork)
        add_subdirectory (xr-meet)
    endif()
    add_subdirectory (xr-room)
    add_subdirectory (xr-voice)
endif()

# pluginlive requires desktop features
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    add_subdirectory (pluginlive)
endif()
