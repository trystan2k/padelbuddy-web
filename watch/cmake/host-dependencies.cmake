# Pinned host dependencies. Pins live here and in tools/fonts/fonts.lock.json only;
# upstream trees are fetched into the build tree, never checked in.
#
# First configure needs network. After that, rebuild disconnected with
#   cmake --preset host-debug -DFETCHCONTENT_FULLY_DISCONNECTED=ON

include(FetchContent)

set(PADEL_LVGL_TAG v9.5.0)
set(PADEL_LVGL_COMMIT 85aa60d18b3d5e5588d7b247abf90198f07c8a63)
set(PADEL_SDL2_TAG release-2.32.10)
set(PADEL_SDL2_COMMIT 5d249570393f7a37e037abf22cd6012a4cc56a71)
# Reference only, never built: https://github.com/lvgl/lv_port_pc_vscode
# branch release/v9.5 at 618e9c78dbbf48f5a4e0e3039bd43644e18f037e

# --- LVGL (software renderer, product lv_conf.h) ---
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/targets/simulator/lv_conf.h" CACHE FILEPATH "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(lvgl
  GIT_REPOSITORY https://github.com/lvgl/lvgl.git
  GIT_TAG ${PADEL_LVGL_COMMIT}
  GIT_PROGRESS TRUE)
FetchContent_MakeAvailable(lvgl)

# --- SDL2: fetched static by default, installed SDL2 only by explicit opt-in ---
# Never fall back to SDL3 or to a different provider silently.
option(PADEL_WATCH_SYSTEM_SDL2 "Use an installed SDL2 (find_package CONFIG) instead of the pinned source" OFF)
if(PADEL_WATCH_SYSTEM_SDL2)
  find_package(SDL2 CONFIG REQUIRED)
  if(TARGET SDL2::SDL2)
    set(PADEL_SDL2_TARGET SDL2::SDL2)
  else()
    message(FATAL_ERROR "System SDL2 package did not provide SDL2::SDL2")
  endif()
else()
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG ${PADEL_SDL2_COMMIT}
    GIT_PROGRESS TRUE)
  FetchContent_MakeAvailable(SDL2)
  set(PADEL_SDL2_TARGET SDL2-static)
endif()

# --- Barlow Semi Condensed (SIL OFL) from google/fonts at a pinned revision ---
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/tools/fonts/fonts.lock.json" PADEL_FONT_LOCK)
string(JSON PADEL_FONT_REV GET "${PADEL_FONT_LOCK}" source revision)
string(JSON PADEL_FONT_DIR_PATH GET "${PADEL_FONT_LOCK}" source directory)
string(JSON PADEL_FONT_COUNT LENGTH "${PADEL_FONT_LOCK}" files)
set(PADEL_FONT_SRC_DIR "${CMAKE_BINARY_DIR}/font-sources")
math(EXPR PADEL_FONT_LAST "${PADEL_FONT_COUNT} - 1")
foreach(i RANGE ${PADEL_FONT_LAST})
  string(JSON PADEL_FONT_FILE MEMBER "${PADEL_FONT_LOCK}" files ${i})
  string(JSON PADEL_FONT_SHA GET "${PADEL_FONT_LOCK}" files "${PADEL_FONT_FILE}")
  file(DOWNLOAD
    "https://raw.githubusercontent.com/google/fonts/${PADEL_FONT_REV}/${PADEL_FONT_DIR_PATH}/${PADEL_FONT_FILE}"
    "${PADEL_FONT_SRC_DIR}/${PADEL_FONT_FILE}"
    EXPECTED_HASH SHA256=${PADEL_FONT_SHA}
    TLS_VERIFY ON)
endforeach()
