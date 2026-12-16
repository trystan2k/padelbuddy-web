# Bootstrap tests (label: bootstrap). Later units add hid / view / screenshot labels.

set(PADEL_TEST_ENV
  "PADEL_WATCH_ROOT=${PROJECT_SOURCE_DIR}"
  "PADEL_BUILD_DIR=${CMAKE_BINARY_DIR}"
  "PADEL_PYTHON=${Python3_EXECUTABLE}"
  "PADEL_CMAKE=${CMAKE_COMMAND}"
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
padel_python_test(toolchain_guards test_toolchain_guards bootstrap)
padel_python_test(firmware_config test_firmware_config bootstrap)
padel_python_test(i18n.generator test_i18n_generator i18n)
padel_python_test(i18n.parity test_catalog_parity i18n)
padel_python_test(fonts.generation test_fonts i18n)
padel_python_test(fonts.installer test_fonts_installer i18n)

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

# --- score-free HID controller (label: hid) ---
add_library(padel_hid_core STATIC
  "${PROJECT_SOURCE_DIR}/src/core/remote_state.cpp"
  "${PROJECT_SOURCE_DIR}/src/core/settings.cpp"
  "${PROJECT_SOURCE_DIR}/src/application/remote_controller.cpp")
target_include_directories(padel_hid_core PUBLIC
  "${PROJECT_SOURCE_DIR}/src" "${PROJECT_SOURCE_DIR}/contracts"
  "${PROJECT_SOURCE_DIR}/targets/simulator")
target_link_libraries(padel_hid_core PUBLIC padel_tokens)
target_compile_options(padel_hid_core PRIVATE -Wall -Wextra -Werror)

function(padel_hid_test name source)
  add_executable(hid_${name} ${source})
  target_include_directories(hid_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(hid_${name} PRIVATE padel_hid_core)
  target_compile_options(hid_${name} PRIVATE -Wall -Wextra -Werror)
  add_test(NAME watch.hid.${name} COMMAND hid_${name})
  set_tests_properties(watch.hid.${name} PROPERTIES LABELS hid)
endfunction()

padel_hid_test(gestures core/gesture_test.cpp)
padel_hid_test(controller application/remote_controller_test.cpp)
padel_hid_test(settings_rules core/settings_test.cpp)
padel_hid_test(settings application/settings_test.cpp)
padel_hid_test(power application/power_test.cpp)
padel_hid_test(contract contracts/hid_contract_test.cpp)

add_test(NAME watch.hid.contract_json COMMAND "${Python3_EXECUTABLE}" -m unittest -v test_hid_contract
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/contracts")
set_tests_properties(watch.hid.contract_json PROPERTIES LABELS hid
  ENVIRONMENT "PADEL_WATCH_ROOT=${PROJECT_SOURCE_DIR}")

# --- shared LVGL screens and interactive host (label: view) ---
set(PADEL_UPPER_LIST "${CMAKE_BINARY_DIR}/generated/upper.txt")
add_custom_command(
  OUTPUT "${PADEL_UPPER_LIST}"
  COMMAND "${Python3_EXECUTABLE}" "${PADEL_FONT_TOOL}/generate_fonts.py" list-upper
    --tokens "${PADEL_TOKENS_FILE}" --catalogs "${PADEL_CATALOG_DIR}" --out "${PADEL_UPPER_LIST}"
  DEPENDS ${PADEL_CATALOG_FILES} "${PADEL_TOKENS_FILE}" "${PADEL_FONT_TOOL}/generate_fonts.py"
  VERBATIM)
add_custom_target(padel_upper_list DEPENDS "${PADEL_UPPER_LIST}")

add_executable(view_tests view/view_tests.cpp)
target_include_directories(view_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(view_tests PRIVATE padel_sim)
target_compile_options(view_tests PRIVATE -Wall -Wextra -Werror)
add_dependencies(view_tests padel_upper_list)
add_test(NAME watch.view.screens COMMAND view_tests "${PADEL_UPPER_LIST}")
set_tests_properties(watch.view.screens PROPERTIES LABELS view ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_test(NAME watch.view.cli COMMAND "${Python3_EXECUTABLE}" -m unittest -v test_cli
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/view")
set_tests_properties(watch.view.cli PROPERTIES LABELS view
  ENVIRONMENT "PADEL_SIM_EXE=$<TARGET_FILE:padel-watch-sim>")

# --- named screenshot gate (label: screenshot) ---
# Pillow comes from hashed requirements into a venv in the build tree (network on first
# configure only). The comparator, manifest and policy live in tests/simulator/.
set(PADEL_SHOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/simulator")
set(PADEL_SHOT_VENV "${CMAKE_BINARY_DIR}/screenshot-venv")
file(SHA256 "${PADEL_SHOT_DIR}/requirements.txt" PADEL_SHOT_REQ_SHA)
set(PADEL_SHOT_STAMP "${PADEL_SHOT_VENV}/.requirements-${PADEL_SHOT_REQ_SHA}")
if(NOT EXISTS "${PADEL_SHOT_STAMP}")
  message(STATUS "Installing pinned Pillow into ${PADEL_SHOT_VENV}")
  execute_process(COMMAND "${Python3_EXECUTABLE}" -m venv "${PADEL_SHOT_VENV}" RESULT_VARIABLE venv_rc)
  execute_process(
    COMMAND "${PADEL_SHOT_VENV}/bin/python" -m pip install --quiet --disable-pip-version-check
      --require-hashes --only-binary=:all: -r "${PADEL_SHOT_DIR}/requirements.txt"
    RESULT_VARIABLE pip_rc)
  if(NOT venv_rc EQUAL 0 OR NOT pip_rc EQUAL 0)
    message(FATAL_ERROR "Could not install the hashed Pillow requirements (needs network once)")
  endif()
  file(WRITE "${PADEL_SHOT_STAMP}" "")
endif()
set(PADEL_SHOT_PY "${PADEL_SHOT_VENV}/bin/python")
set(PADEL_SHOT_ARTIFACTS "${CMAKE_BINARY_DIR}/screenshot-artifacts")
set(PADEL_SHOT_ENV "PADEL_WATCH_ROOT=${PROJECT_SOURCE_DIR}" "PADEL_SIM_EXE=$<TARGET_FILE:padel-watch-sim>")

add_test(NAME watch.screen.manifest COMMAND "${PADEL_SHOT_PY}" -m unittest -v test_manifest
  WORKING_DIRECTORY "${PADEL_SHOT_DIR}")
add_test(NAME watch.screen.comparator COMMAND "${PADEL_SHOT_PY}" -m unittest -v test_comparator
  WORKING_DIRECTORY "${PADEL_SHOT_DIR}")
set_tests_properties(watch.screen.manifest watch.screen.comparator PROPERTIES
  LABELS screenshot ENVIRONMENT "${PADEL_SHOT_ENV}")

file(READ "${PADEL_SHOT_DIR}/screens.json" PADEL_SHOT_MANIFEST)
string(JSON PADEL_SHOT_COUNT LENGTH "${PADEL_SHOT_MANIFEST}" fixtures)
math(EXPR PADEL_SHOT_LAST "${PADEL_SHOT_COUNT} - 1")
foreach(pair "es-ES;es" "en;en" "pt-BR;pt")
  list(GET pair 0 shot_locale)
  list(GET pair 1 shot_dir)
  foreach(i RANGE ${PADEL_SHOT_LAST})
    string(JSON shot_fixture MEMBER "${PADEL_SHOT_MANIFEST}" fixtures ${i})
    add_test(NAME watch.screen.${shot_dir}.${shot_fixture}
      COMMAND "${PADEL_SHOT_PY}" "${PADEL_SHOT_DIR}/compare-screenshot.py" fixture
        --exe "$<TARGET_FILE:padel-watch-sim>" --locale ${shot_locale} --fixture ${shot_fixture}
        --manifest "${PADEL_SHOT_DIR}/screens.json"
        --screens-dir "${PROJECT_SOURCE_DIR}/docs/design/screens"
        --artifacts "${PADEL_SHOT_ARTIFACTS}" --always)
    set_tests_properties(watch.screen.${shot_dir}.${shot_fixture} PROPERTIES LABELS screenshot)
  endforeach()
endforeach()

# --- firmware portable logic on the host, with fakes (label: firmware) ---
# The adapters are plain C++17 with no ESP-IDF includes; the ESP layer that maps them to
# NVS, the BSP and the PMIC lives next to them and is built only by the firmware target.
set(PADEL_FIRMWARE_ADAPTERS "${PROJECT_SOURCE_DIR}/targets/firmware/main/adapters")
add_library(padel_firmware_portable STATIC
  "${PADEL_FIRMWARE_ADAPTERS}/settings_codec.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/nvs_settings_store.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/panel_power.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/battery_monitor.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/touch_router.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/boot_sequence.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/ble_hid_transport.cpp"
  "${PADEL_FIRMWARE_ADAPTERS}/peer_id.cpp")
target_include_directories(padel_firmware_portable PUBLIC "${PROJECT_SOURCE_DIR}/targets/firmware/main")
target_link_libraries(padel_firmware_portable PUBLIC padel_hid_core)
target_compile_options(padel_firmware_portable PRIVATE -Wall -Wextra -Werror)

function(padel_firmware_test name source)
  add_executable(firmware_${name} ${source})
  target_include_directories(firmware_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/firmware")
  target_link_libraries(firmware_${name} PRIVATE padel_firmware_portable ${ARGN})
  target_compile_options(firmware_${name} PRIVATE -Wall -Wextra -Werror)
  add_test(NAME watch.firmware.${name} COMMAND firmware_${name})
  set_tests_properties(watch.firmware.${name} PROPERTIES LABELS firmware)
endfunction()

padel_firmware_test(settings_codec firmware/settings_codec_test.cpp)
padel_firmware_test(nvs_store firmware/nvs_store_test.cpp)
padel_firmware_test(panel_power firmware/panel_power_test.cpp)
padel_firmware_test(battery firmware/battery_test.cpp)
padel_firmware_test(touch_router firmware/touch_router_test.cpp)
padel_firmware_test(boot firmware/boot_test.cpp padel_ui)
padel_firmware_test(ble_hid_transport firmware/ble_hid_transport_test.cpp)
padel_firmware_test(report_map firmware/report_map_test.cpp)
padel_firmware_test(ccc_decode firmware/ccc_decode_test.cpp)
padel_firmware_test(ble_hid_only firmware/ble_hid_only_test.cpp padel_ui)

add_test(NAME watch.firmware.package COMMAND "${Python3_EXECUTABLE}" -m unittest -v test_package
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/firmware")
set_tests_properties(watch.firmware.package PROPERTIES LABELS firmware
  ENVIRONMENT "PADEL_WATCH_ROOT=${PROJECT_SOURCE_DIR}")
