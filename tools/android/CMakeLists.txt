# libmain.so (the recompiled game) plus SDL2 and SDL2_ttf for Android.
# SDL2_SRC: SDL2 release source; TTF_SRC: SDL2_ttf release source (vendored FreeType).
cmake_minimum_required(VERSION 3.22)
project(nfspu C CXX)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(R ${ROOT}/tools/pcrecomp/runtime)

add_subdirectory(${SDL2_SRC} SDL2 EXCLUDE_FROM_ALL)
# the game includes <SDL2/SDL.h>
set(INC ${CMAKE_BINARY_DIR}/include)
file(MAKE_DIRECTORY ${INC})
file(CREATE_LINK ${SDL2_SRC}/include ${INC}/SDL2 SYMBOLIC)
file(COPY ${TTF_SRC}/SDL_ttf.h DESTINATION ${INC}/ttf/SDL2)
set(SDL2TTF_VENDORED ON)
set(SDL2TTF_HARFBUZZ OFF)
set(SDL2TTF_SAMPLES OFF)
set(SDL2TTF_INSTALL OFF)
set(BUILD_SHARED_LIBS OFF)
add_subdirectory(${TTF_SRC} SDL2_ttf EXCLUDE_FROM_ALL)

file(GLOB GAME ${ROOT}/work/gen/*.c ${R}/win32hle/*.c ${ROOT}/src/*.c)
list(FILTER GAME EXCLUDE REGEX "(_selftest|/recomp_part)\\.c$")
add_library(main SHARED ${GAME})
target_include_directories(main PRIVATE ${INC} ${INC}/ttf ${R}/recomp32 ${R}/win32hle ${ROOT}/work/gen)
# the same switches as tools/build_fast.sh; hidden: no GOT on the guest registers
target_compile_definitions(main PRIVATE RECOMP_MEM_BASE=0x200000000ull RECOMP_LOCAL_REGS RECOMP_X87_RING RECOMP_X87_LOCAL)
target_compile_options(main PRIVATE -O2 -w -fvisibility=hidden -fsigned-char -fwrapv -fno-strict-aliasing -ffp-contract=off)
target_link_options(main PRIVATE -Wl,--no-undefined -Wl,-z,max-page-size=16384)
target_link_libraries(main PRIVATE SDL2_ttf::SDL2_ttf-static SDL2 m log)
