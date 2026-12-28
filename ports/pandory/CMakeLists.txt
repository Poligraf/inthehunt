# In the Hunt for the Pandory DX (and a host build for tests). Configure from this folder:
#   cmake -S ports/pandory -B build/pandory -G Ninja -DCMAKE_TOOLCHAIN_FILE=ports/pandory/linaro_armhf.cmake \
#         -DCMAKE_BUILD_TYPE=Release -DPANDORY_SDK=/opt/pandorydx
# Host build (PC SDL2, for tests): cmake -S ports/pandory -B build/host -G Ninja -DINTHEHUNT_HOST=ON
cmake_minimum_required(VERSION 3.13)
project(InTheHuntPandory C CXX)

option(INTHEHUNT_HOST "Build for this PC (PC SDL2) instead of the device" OFF)
option(INTHEHUNT_TEST "Host tests: scripted keys and screenshots (never for the device)" OFF)
set(PANDORY_SDK "/opt/pandorydx" CACHE PATH "pandorydx-toolchain checkout")
set(SDL2_INCLUDE "" CACHE PATH "SDL 2.0.7 headers (the folder with SDL.h); default: the shared copy in the toolchain checkout")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
set(SRC "${ROOT}/src")
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(INTHEHUNT_PGO "" CACHE STRING "Profile-guided build: gen (instrumented, writes profiles under <game folder>/gcov) or use (reads them); see pgo.sh")
set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG" CACHE STRING "")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG" CACHE STRING "")

set(GAME_NAMES native import clock cycle_costs timing_options settings input menu scene ga20 audio_driver audio_notes
    boot video dispatch title title_master gameover enemy_target stage fire camera torpedo contact terrain death score
    candidates player frame frame_video palette view shadow)
set(SOURCES "")
foreach(n ${GAME_NAMES})
    list(APPEND SOURCES "${SRC}/world_${n}.c")
endforeach()
file(GLOB LZMA_SOURCES "${SRC}/third_party/lzma-sdk/*.c")
list(APPEND SOURCES "${SRC}/third_party/puff/puff.c" ${LZMA_SOURCES}
    world_window_sdl.c world_audio_output_sdl.c world_setup_pandory.c world_gpu_none.c pandory_main.c)
set(CXX_SOURCES "${SRC}/world_ym.cpp" "${SRC}/third_party/ymfm/ymfm_opm.cpp")

add_executable(InTheHunt ${SOURCES} ${CXX_SOURCES})
target_include_directories(InTheHunt PRIVATE "${SRC}")
# The Win32 shim: windows.h, bcrypt.h, io.h for the shared sources.
target_include_directories(InTheHunt SYSTEM BEFORE PRIVATE "${CMAKE_CURRENT_LIST_DIR}/shim")
target_include_directories(InTheHunt PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_definitions(InTheHunt PRIVATE _GNU_SOURCE=1 Z7_NO_METHODS_FILTERS INTHEHUNT_PANDORY=1)
target_compile_options(InTheHunt PRIVATE -fsigned-char -Wall -Wno-unused-function)
set_target_properties(InTheHunt PROPERTIES SKIP_BUILD_RPATH ON)
if(INTHEHUNT_PGO STREQUAL "gen")
    target_compile_options(InTheHunt PRIVATE -fprofile-generate)
    target_link_options(InTheHunt PRIVATE -fprofile-generate)
    target_compile_definitions(InTheHunt PRIVATE INTHEHUNT_PGO_GEN=1)
elseif(INTHEHUNT_PGO STREQUAL "use")
    # Functions that differ between the training build and this one (the training hooks) simply get no profile.
    target_compile_options(InTheHunt PRIVATE -fprofile-use -fprofile-correction -Wno-coverage-mismatch -Wno-error=coverage-mismatch)
endif()

if(INTHEHUNT_TEST)
    target_compile_definitions(InTheHunt PRIVATE INTHEHUNT_PANDORY_TEST=1 INTHEHUNT_PANDORY_SCALING_TEST=1)
endif()

if(INTHEHUNT_HOST)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2)
    target_include_directories(InTheHunt PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(InTheHunt PRIVATE ${SDL2_LIBRARIES} m pthread)
    set(OUT "${CMAKE_BINARY_DIR}/bin/host")
else()
    if(NOT SDL2_INCLUDE)
        file(GLOB _inc "${PANDORY_SDK}/ports/.cache/inc207/SDL2")
        set(SDL2_INCLUDE "${_inc}")
    endif()
    if(NOT EXISTS "${SDL2_INCLUDE}/SDL.h")
        message(FATAL_ERROR "SDL 2.0.7 headers not found. Pass -DSDL2_INCLUDE=<folder with SDL.h>.")
    endif()
    set(PANDORY_LIBS "${PANDORY_SDK}/libraries_from_pandoradx")
    if(NOT EXISTS "${PANDORY_LIBS}/libSDL2-2.0.so.0")
        message(FATAL_ERROR "The device's libSDL2-2.0.so.0 was not found in ${PANDORY_LIBS}.")
    endif()
    target_include_directories(InTheHunt PRIVATE "${SDL2_INCLUDE}")
    # Link against the device's own SDL: the link then proves every SDL function the game calls exists there.
    target_link_libraries(InTheHunt PRIVATE "${PANDORY_LIBS}/libSDL2-2.0.so.0" m pthread dl)
    target_link_options(InTheHunt PRIVATE -s "-Wl,-rpath-link,${PANDORY_LIBS}" -Wl,--allow-shlib-undefined)
    set(OUT "${CMAKE_BINARY_DIR}/bin/pandory/inthehunt")
endif()
set_target_properties(InTheHunt PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${OUT}")
