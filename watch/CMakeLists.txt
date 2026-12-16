cmake_minimum_required(VERSION 3.25)
include(cmake/version.cmake)
project(padel_watch VERSION ${PADEL_WATCH_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(Python3_FIND_FRAMEWORK LAST)
set(Python3_FIND_STRATEGY LOCATION)
# The hashed Pillow wheels (tests/simulator/requirements.txt) are CPython 3.13 only.
find_package(Python3 3.13...<3.14 REQUIRED COMPONENTS Interpreter)

include(cmake/host-dependencies.cmake)
include(cmake/shared-ui.cmake)

enable_testing()
add_subdirectory(targets/simulator)
add_subdirectory(tests)
