# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# The native part of the Android build (tools/android/build-apk.sh): SDL2 from its source and
# the game as libmain.so, for one ABI per configure.
cmake_minimum_required(VERSION 3.16)
project(gtetrinet-ng-android C)
set(GTN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(GTN_VERSION "0.0.0-dev" CACHE STRING "")
set(SDL_SRC "" CACHE PATH "SDL2 source tree")
set(GTN_WARPZONE_DIR "" CACHE PATH "libwarpzone for this ABI, if there is one")
option(GTN_FAULT_REPORTS "send anonymous fault reports to Warpzone (needs GTN_WARPZONE_DIR)" OFF)
if(GTN_FAULT_REPORTS AND GTN_WARPZONE_DIR)
  set(GTN_FAULT_REPORTS_VALUE 1)
else()
  set(GTN_FAULT_REPORTS_VALUE 0)
endif()
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory(${SDL_SRC} sdl)
configure_file(${GTN_ROOT}/cmake/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h @ONLY)
file(READ ${GTN_ROOT}/legacy/themes/default/blocks.png _gtn_blocks HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _gtn_blocks "${_gtn_blocks}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/blocks_png.h
  "static const unsigned char gtn_blocks_png[] = {${_gtn_blocks}};\n")
file(READ ${GTN_ROOT}/legacy/themes/small/blocks.png _gtn_small HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _gtn_small "${_gtn_small}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/small_png.h
  "static const unsigned char gtn_small_png[] = {${_gtn_small}};\n")
set(S ${GTN_ROOT}/src)
add_library(main SHARED
  ${S}/core/tn_protocol.c ${S}/core/tn_game.c ${S}/core/tn_net.c ${S}/core/tn_client.c
  ${S}/core/tn_server.c ${S}/core/tn_bot.c ${S}/core/tn_query.c ${S}/core/tn_replay.c
  ${S}/app/main.c ${S}/app/render.c ${S}/app/input.c ${S}/app/ui.c ${S}/app/fault.c
  ${S}/app/settings.c ${S}/app/browser.c ${S}/app/i18n.c ${S}/app/sound.c ${S}/app/warpzone.c ${S}/app/baseline.c ${S}/app/achieve.c ${S}/app/replay.c ${S}/app/themes.c)
target_include_directories(main PRIVATE ${S}/core ${S}/app ${GTN_ROOT}/third_party ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_compile_options(main PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(main SDL2::SDL2 log m)
if(GTN_WARPZONE_DIR)
  target_compile_definitions(main PRIVATE GTN_WARPZONE=1)
  target_include_directories(main PRIVATE ${GTN_WARPZONE_DIR}/include)
  target_link_libraries(main ${GTN_WARPZONE_DIR}/lib/libwarpzone.a log dl m)
endif()
