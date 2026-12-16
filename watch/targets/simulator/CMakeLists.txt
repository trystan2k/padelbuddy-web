# Host simulator: SDL2 window + LVGL software renderer, plus generated assets.

# Source list and asset generation are shared with the firmware (cmake/shared-ui.cmake).
padel_add_shared_assets("${CMAKE_BINARY_DIR}/generated" "${Python3_EXECUTABLE}" "${PADEL_FONT_SRC_DIR}")

add_library(padel_i18n STATIC ${PADEL_SHARED_I18N_SOURCES} ${PADEL_GENERATED_I18N_SOURCES})
target_include_directories(padel_i18n PUBLIC "${PROJECT_SOURCE_DIR}/src" "${PADEL_GEN_DIR}")
target_compile_options(padel_i18n PRIVATE -Wall -Wextra -Werror)

add_library(padel_fonts STATIC ${PADEL_GENERATED_FONT_SOURCES})
target_include_directories(padel_fonts PUBLIC "${PADEL_GEN_DIR}")
target_link_libraries(padel_fonts PUBLIC lvgl)

add_library(padel_tokens INTERFACE)
target_include_directories(padel_tokens INTERFACE "${PADEL_GEN_DIR}")
add_dependencies(padel_tokens padel_generated)
add_dependencies(padel_i18n padel_generated)
add_dependencies(padel_fonts padel_generated)

add_library(padel_ui STATIC ${PADEL_SHARED_UI_SOURCES})
target_include_directories(padel_ui PUBLIC "${PROJECT_SOURCE_DIR}/src" "${PROJECT_SOURCE_DIR}/contracts")
target_link_libraries(padel_ui PUBLIC lvgl padel_i18n padel_fonts padel_tokens)
target_compile_definitions(padel_ui PUBLIC PADEL_WATCH_VERSION="${PROJECT_VERSION}")
target_compile_options(padel_ui PRIVATE -Wall -Wextra -Werror)

add_library(padel_sim STATIC sdl_display.cpp sim_world.cpp scenario_runner.cpp png_writer.cpp sim_app.cpp)
target_include_directories(padel_sim PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(padel_sim PUBLIC padel_ui ${PADEL_SDL2_TARGET})
target_compile_options(padel_sim PRIVATE -Wall -Wextra -Werror)

add_executable(padel-watch-sim main.cpp)
target_link_libraries(padel-watch-sim PRIVATE padel_sim)
target_compile_options(padel-watch-sim PRIVATE -Wall -Wextra -Werror)

# Shared with tests/.
foreach(var PADEL_GEN_DIR PADEL_I18N_ARGS PADEL_FONT_ARGS)
  set(${var} "${${var}}" PARENT_SCOPE)
endforeach()
