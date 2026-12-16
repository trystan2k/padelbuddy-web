# ESP-IDF project for the Waveshare ESP32-S3-Touch-AMOLED-2.06. The shared UI, core and
# application code comes from components/padel_shared, the same sources as the simulator.
cmake_minimum_required(VERSION 3.16)

# Single version source (host project() reads it too).
include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/version.cmake)
set(PROJECT_VER "${PADEL_WATCH_VERSION}")

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(padel_watch)
