# Build inputs shared by every target (host simulator and ESP32-S3 firmware): the source
# list of the shared UI/core/application code and the generated i18n, token and font
# assets. One list and one generation function, so both targets compile the same code.

get_filename_component(PADEL_WATCH_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(PADEL_CATALOG_DIR "${PADEL_WATCH_ROOT}/src/ui/i18n/catalogs")
set(PADEL_TOKENS_FILE "${PADEL_WATCH_ROOT}/docs/design/design-tokens.json")
set(PADEL_I18N_TOOL "${PADEL_WATCH_ROOT}/tools/i18n")
set(PADEL_FONT_TOOL "${PADEL_WATCH_ROOT}/tools/fonts")
set(PADEL_CATALOG_FILES
  "${PADEL_CATALOG_DIR}/es-ES.json" "${PADEL_CATALOG_DIR}/en.json" "${PADEL_CATALOG_DIR}/pt-BR.json")
set(PADEL_FONT_NAMES title team body buttonLg button status strip micro chip)

# Hand-written sources (generated ones come from padel_add_shared_assets).
set(PADEL_SHARED_I18N_SOURCES
  "${PADEL_WATCH_ROOT}/src/ui/i18n/format.cpp")
set(PADEL_SHARED_UI_SOURCES
  "${PADEL_WATCH_ROOT}/src/ui/i18n/case.cpp"
  "${PADEL_WATCH_ROOT}/src/ui/theme/theme.cpp"
  "${PADEL_WATCH_ROOT}/src/ui/components/components.cpp"
  "${PADEL_WATCH_ROOT}/src/ui/components/icons.cpp"
  "${PADEL_WATCH_ROOT}/src/ui/presenter/presenter.cpp"
  "${PADEL_WATCH_ROOT}/src/ui/screens/screens.cpp"
  "${PADEL_WATCH_ROOT}/src/ui/screens/ui_host.cpp"
  "${PADEL_WATCH_ROOT}/src/core/remote_state.cpp"
  "${PADEL_WATCH_ROOT}/src/core/settings.cpp"
  "${PADEL_WATCH_ROOT}/src/application/remote_controller.cpp")
set(PADEL_SHARED_SOURCES ${PADEL_SHARED_I18N_SOURCES} ${PADEL_SHARED_UI_SOURCES})

# Declares the commands that turn catalogs, tokens and pinned fonts into typed C++ and
# LVGL C fonts, plus the padel_generated and i18n-check targets. Call it once per
# project directory. Sets, in the caller's scope:
#   PADEL_GEN_DIR, PADEL_I18N_ARGS, PADEL_FONT_ARGS            (shared with tests)
#   PADEL_I18N_OUTPUTS, PADEL_FONT_OUTPUTS                     (all generated files)
#   PADEL_GENERATED_I18N_SOURCES, PADEL_GENERATED_FONT_SOURCES (.cpp/.c to compile)
function(padel_add_shared_assets GEN_DIR PYTHON FONT_SRC_DIR)
  set(i18n_outputs
    "${GEN_DIR}/i18n_catalog.gen.h" "${GEN_DIR}/i18n_catalog.gen.cpp" "${GEN_DIR}/design_tokens.gen.h")
  set(i18n_args --catalogs "${PADEL_CATALOG_DIR}" --tokens "${PADEL_TOKENS_FILE}" --out "${GEN_DIR}")
  add_custom_command(
    OUTPUT ${i18n_outputs}
    COMMAND "${PYTHON}" "${PADEL_I18N_TOOL}/generate_i18n.py" generate ${i18n_args}
    DEPENDS ${PADEL_CATALOG_FILES} "${PADEL_TOKENS_FILE}"
      "${PADEL_I18N_TOOL}/generate_i18n.py" "${PADEL_I18N_TOOL}/catalog.py"
    COMMENT "Generating i18n catalog and design tokens"
    VERBATIM)

  set(font_outputs "${GEN_DIR}/fonts.gen.h" "${GEN_DIR}/fonts.gen.cpp" "${GEN_DIR}/fonts.manifest.json")
  set(font_sources "${GEN_DIR}/fonts.gen.cpp")
  foreach(name ${PADEL_FONT_NAMES})
    list(APPEND font_outputs "${GEN_DIR}/pb_font_${name}.c")
    list(APPEND font_sources "${GEN_DIR}/pb_font_${name}.c")
  endforeach()
  set(font_args --tokens "${PADEL_TOKENS_FILE}" --catalogs "${PADEL_CATALOG_DIR}"
    --font-dir "${FONT_SRC_DIR}" --out "${GEN_DIR}")
  add_custom_command(
    OUTPUT ${font_outputs}
    COMMAND "${PYTHON}" "${PADEL_FONT_TOOL}/generate_fonts.py" generate ${font_args}
      --work "${CMAKE_BINARY_DIR}/font-tools"
    DEPENDS ${PADEL_CATALOG_FILES} "${PADEL_TOKENS_FILE}"
      "${PADEL_FONT_TOOL}/generate_fonts.py" "${PADEL_FONT_TOOL}/fonts.lock.json"
      "${PADEL_FONT_TOOL}/styles.json" "${PADEL_FONT_TOOL}/package.json" "${PADEL_FONT_TOOL}/package-lock.json"
      "${PADEL_I18N_TOOL}/catalog.py"
    COMMENT "Generating LVGL fonts"
    VERBATIM)

  add_custom_target(padel_generated DEPENDS ${i18n_outputs} ${font_outputs})

  # Re-validates catalogs and verifies generated assets are current.
  add_custom_target(i18n-check
    COMMAND "${PYTHON}" "${PADEL_I18N_TOOL}/generate_i18n.py" check ${i18n_args}
    COMMAND "${PYTHON}" "${PADEL_FONT_TOOL}/generate_fonts.py" check ${font_args}
    DEPENDS padel_generated
    COMMENT "Checking i18n catalogs and generated assets"
    VERBATIM)

  set(PADEL_GEN_DIR "${GEN_DIR}" PARENT_SCOPE)
  set(PADEL_I18N_ARGS ${i18n_args} PARENT_SCOPE)
  set(PADEL_FONT_ARGS ${font_args} PARENT_SCOPE)
  set(PADEL_I18N_OUTPUTS ${i18n_outputs} PARENT_SCOPE)
  set(PADEL_FONT_OUTPUTS ${font_outputs} PARENT_SCOPE)
  set(PADEL_GENERATED_I18N_SOURCES "${GEN_DIR}/i18n_catalog.gen.cpp" PARENT_SCOPE)
  set(PADEL_GENERATED_FONT_SOURCES ${font_sources} PARENT_SCOPE)
endfunction()
