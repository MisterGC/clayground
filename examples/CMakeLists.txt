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

# topdown uses clay_network: not built for WASM, and iOS builds lack the
# plugin (#476)
if (NOT (EMSCRIPTEN OR IOS))
    add_subdirectory (topdown)
endif()

# pluginlive requires desktop features
if (NOT (ANDROID OR IOS OR EMSCRIPTEN))
    add_subdirectory (pluginlive)
endif()
