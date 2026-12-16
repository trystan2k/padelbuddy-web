# Bootstrap tests (label: bootstrap). Later units add hid / view / screenshot labels.

set(PADEL_TEST_ENV
  "PADEL_WATCH_ROOT=${PROJECT_SOURCE_DIR}"
  "PADEL_BUILD_DIR=${CMAKE_BINARY_DIR}"
  "PADEL_PYTHON=${Python3_EXECUTABLE}"
  "PADEL_SYSTEM_SDL2=${PADEL_WATCH_SYSTEM_SDL2}")

add_executable(bootstrap_tests bootstrap/bootstrap_tests.cpp)
target_link_libraries(bootstrap_tests PRIVATE padel_i18n padel_fonts lvgl)
target_compile_options(bootstrap_tests PRIVATE -Wall -Wextra -Werror)

set(PADEL_GLYPH_LIST "${CMAKE_BINARY_DIR}/generated/glyphs.txt")
add_custom_command(
  OUTPUT "${PADEL_GLYPH_LIST}"
  COMMAND "${Python3_EXECUTABLE}" "${PADEL_FONT_TOOL}/generate_fonts.py" list-glyphs
    --tokens "${PADEL_TOKENS_FILE}" --catalogs "${PADEL_CATALOG_DIR}" --out "${PADEL_GLYPH_LIST}"
  DEPENDS ${PADEL_CATALOG_FILES} "${PADEL_TOKENS_FILE}" "${PADEL_FONT_TOOL}/generate_fonts.py"
  VERBATIM)
add_custom_target(padel_glyph_list DEPENDS "${PADEL_GLYPH_LIST}")
add_dependencies(bootstrap_tests padel_glyph_list)

function(padel_bootstrap_test name)
  add_test(NAME watch.bootstrap.${name} COMMAND ${ARGN})
  set_tests_properties(watch.bootstrap.${name} PROPERTIES LABELS bootstrap)
endfunction()

function(padel_python_test name module)
  padel_bootstrap_test(${name} "${Python3_EXECUTABLE}" -m unittest -v ${module})
  set_tests_properties(watch.bootstrap.${name} PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/${ARGV2}"
    ENVIRONMENT "${PADEL_TEST_ENV}")
endfunction()

padel_python_test(pins test_pins bootstrap)
padel_python_test(i18n.generator test_i18n_generator i18n)
padel_python_test(i18n.parity test_catalog_parity i18n)
padel_python_test(fonts.generation test_fonts i18n)

padel_bootstrap_test(i18n.check
  "${Python3_EXECUTABLE}" "${PADEL_I18N_TOOL}/generate_i18n.py" check ${PADEL_I18N_ARGS})
padel_bootstrap_test(fonts.check
  "${Python3_EXECUTABLE}" "${PADEL_FONT_TOOL}/generate_fonts.py" check ${PADEL_FONT_ARGS})

padel_bootstrap_test(catalog_and_glyphs bootstrap_tests "${PADEL_GLYPH_LIST}")

# Real simulator path under SDL's dummy video driver: window and buffer must be 410 x 502.
padel_bootstrap_test(sdl_window padel-watch-sim --smoke)
set_tests_properties(watch.bootstrap.sdl_window PROPERTIES
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
  PASS_REGULAR_EXPRESSION "window=410x502 buffer=410x502 locale=es-ES driver=dummy")
padel_bootstrap_test(sdl_window.locales
  "${Python3_EXECUTABLE}" -c
  "import os,subprocess,sys; exe=sys.argv[1]; env=dict(os.environ, SDL_VIDEODRIVER='dummy'); [subprocess.run([exe,'--smoke','--locale',l],env=env,check=True) for l in ('es-ES','en','pt-BR')]"
  "$<TARGET_FILE:padel-watch-sim>")
