# The same shared sources and generated assets the simulator builds (cmake/shared-ui.cmake).
if(CMAKE_BUILD_EARLY_EXPANSION)
  # Requirement scan pass: no custom commands or downloads here.
  idf_component_register(REQUIRES lvgl__lvgl)
else()
  include(${CMAKE_CURRENT_LIST_DIR}/../../../../cmake/shared-ui.cmake)
  include(${CMAKE_CURRENT_LIST_DIR}/../../../../cmake/font-assets.cmake)

  set(PADEL_FONT_SRC_DIR "${CMAKE_BINARY_DIR}/font-sources")
  padel_fetch_font_assets("${PADEL_WATCH_ROOT}/tools/fonts/fonts.lock.json" "${PADEL_FONT_SRC_DIR}"
    "https://raw.githubusercontent.com/google/fonts")
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated")  # include dir must exist at configure
  padel_add_shared_assets("${CMAKE_BINARY_DIR}/generated" "${PYTHON}" "${PADEL_FONT_SRC_DIR}")

  idf_component_register(
    SRCS ${PADEL_SHARED_SOURCES} ${PADEL_GENERATED_I18N_SOURCES} ${PADEL_GENERATED_FONT_SOURCES}
    INCLUDE_DIRS "${PADEL_WATCH_ROOT}/src" "${PADEL_WATCH_ROOT}/contracts" "${PADEL_GEN_DIR}"
    REQUIRES lvgl__lvgl)

  add_dependencies(${COMPONENT_LIB} padel_generated)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC PADEL_WATCH_VERSION="${PADEL_WATCH_VERSION}")
  target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
endif()
