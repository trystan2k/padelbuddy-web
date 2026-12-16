# Host simulator: SDL2 window + LVGL software renderer, plus generated assets.

set(PADEL_GEN_DIR "${CMAKE_BINARY_DIR}/generated")
set(PADEL_CATALOG_DIR "${PROJECT_SOURCE_DIR}/src/ui/i18n/catalogs")
set(PADEL_TOKENS_FILE "${PROJECT_SOURCE_DIR}/docs/design/design-tokens.json")
set(PADEL_I18N_TOOL "${PROJECT_SOURCE_DIR}/tools/i18n")
set(PADEL_FONT_TOOL "${PROJECT_SOURCE_DIR}/tools/fonts")
set(PADEL_CATALOG_FILES
  "${PADEL_CATALOG_DIR}/es-ES.json" "${PADEL_CATALOG_DIR}/en.json" "${PADEL_CATALOG_DIR}/pt-BR.json")

# --- catalogs and tokens -> typed C++ ---
set(PADEL_I18N_OUTPUTS
  "${PADEL_GEN_DIR}/i18n_catalog.gen.h" "${PADEL_GEN_DIR}/i18n_catalog.gen.cpp"
  "${PADEL_GEN_DIR}/design_tokens.gen.h")
set(PADEL_I18N_ARGS --catalogs "${PADEL_CATALOG_DIR}" --tokens "${PADEL_TOKENS_FILE}" --out "${PADEL_GEN_DIR}")
add_custom_command(
  OUTPUT ${PADEL_I18N_OUTPUTS}
  COMMAND "${Python3_EXECUTABLE}" "${PADEL_I18N_TOOL}/generate_i18n.py" generate ${PADEL_I18N_ARGS}
  DEPENDS ${PADEL_CATALOG_FILES} "${PADEL_TOKENS_FILE}"
    "${PADEL_I18N_TOOL}/generate_i18n.py" "${PADEL_I18N_TOOL}/catalog.py"
  COMMENT "Generating i18n catalog and design tokens"
  VERBATIM)

# --- pinned Barlow TTFs -> LVGL C fonts (HID text styles only) ---
set(PADEL_FONT_NAMES title team body buttonLg button status strip micro chip)
set(PADEL_FONT_OUTPUTS "${PADEL_GEN_DIR}/fonts.gen.h" "${PADEL_GEN_DIR}/fonts.gen.cpp" "${PADEL_GEN_DIR}/fonts.manifest.json")
foreach(name ${PADEL_FONT_NAMES})
  list(APPEND PADEL_FONT_OUTPUTS "${PADEL_GEN_DIR}/pb_font_${name}.c")
endforeach()
set(PADEL_FONT_ARGS --tokens "${PADEL_TOKENS_FILE}" --catalogs "${PADEL_CATALOG_DIR}"
  --font-dir "${PADEL_FONT_SRC_DIR}" --out "${PADEL_GEN_DIR}")
add_custom_command(
  OUTPUT ${PADEL_FONT_OUTPUTS}
  COMMAND "${Python3_EXECUTABLE}" "${PADEL_FONT_TOOL}/generate_fonts.py" generate ${PADEL_FONT_ARGS}
    --work "${CMAKE_BINARY_DIR}/font-tools"
  DEPENDS ${PADEL_CATALOG_FILES} "${PADEL_TOKENS_FILE}"
    "${PADEL_FONT_TOOL}/generate_fonts.py" "${PADEL_FONT_TOOL}/fonts.lock.json"
    "${PADEL_FONT_TOOL}/styles.json" "${PADEL_FONT_TOOL}/package.json" "${PADEL_FONT_TOOL}/package-lock.json"
    "${PADEL_I18N_TOOL}/catalog.py"
  COMMENT "Generating LVGL fonts"
  VERBATIM)

add_custom_target(padel_generated DEPENDS ${PADEL_I18N_OUTPUTS} ${PADEL_FONT_OUTPUTS})

# Re-validates catalogs and verifies generated assets are current.
add_custom_target(i18n-check
  COMMAND "${Python3_EXECUTABLE}" "${PADEL_I18N_TOOL}/generate_i18n.py" check ${PADEL_I18N_ARGS}
  COMMAND "${Python3_EXECUTABLE}" "${PADEL_FONT_TOOL}/generate_fonts.py" check ${PADEL_FONT_ARGS}
  DEPENDS padel_generated
  COMMENT "Checking i18n catalogs and generated assets"
  VERBATIM)

add_library(padel_i18n STATIC
  "${PROJECT_SOURCE_DIR}/src/ui/i18n/format.cpp"
  "${PADEL_GEN_DIR}/i18n_catalog.gen.cpp")
target_include_directories(padel_i18n PUBLIC "${PROJECT_SOURCE_DIR}/src" "${PADEL_GEN_DIR}")
target_compile_options(padel_i18n PRIVATE -Wall -Wextra -Werror)

set(PADEL_FONT_SOURCES "${PADEL_GEN_DIR}/fonts.gen.cpp")
foreach(name ${PADEL_FONT_NAMES})
  list(APPEND PADEL_FONT_SOURCES "${PADEL_GEN_DIR}/pb_font_${name}.c")
endforeach()
add_library(padel_fonts STATIC ${PADEL_FONT_SOURCES})
target_include_directories(padel_fonts PUBLIC "${PADEL_GEN_DIR}")
target_link_libraries(padel_fonts PUBLIC lvgl)

add_library(padel_tokens INTERFACE)
target_include_directories(padel_tokens INTERFACE "${PADEL_GEN_DIR}")
add_dependencies(padel_tokens padel_generated)
add_dependencies(padel_i18n padel_generated)
add_dependencies(padel_fonts padel_generated)

add_library(padel_ui STATIC
  "${PROJECT_SOURCE_DIR}/src/ui/i18n/case.cpp"
  "${PROJECT_SOURCE_DIR}/src/ui/theme/theme.cpp"
  "${PROJECT_SOURCE_DIR}/src/ui/components/components.cpp"
  "${PROJECT_SOURCE_DIR}/src/ui/components/icons.cpp"
  "${PROJECT_SOURCE_DIR}/src/ui/presenter/presenter.cpp"
  "${PROJECT_SOURCE_DIR}/src/ui/screens/screens.cpp"
  "${PROJECT_SOURCE_DIR}/src/ui/screens/ui_host.cpp"
  "${PROJECT_SOURCE_DIR}/src/core/remote_state.cpp"
  "${PROJECT_SOURCE_DIR}/src/core/settings.cpp"
  "${PROJECT_SOURCE_DIR}/src/application/remote_controller.cpp")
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
foreach(var PADEL_GEN_DIR PADEL_CATALOG_DIR PADEL_CATALOG_FILES PADEL_TOKENS_FILE PADEL_I18N_TOOL
    PADEL_FONT_TOOL PADEL_I18N_ARGS PADEL_FONT_ARGS)
  set(${var} "${${var}}" PARENT_SCOPE)
endforeach()
