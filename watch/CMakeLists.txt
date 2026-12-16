cmake_minimum_required(VERSION 3.25)
project(padel_watch LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(Python3_FIND_FRAMEWORK LAST)
set(Python3_FIND_STRATEGY LOCATION)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

include(cmake/host-dependencies.cmake)

enable_testing()
add_subdirectory(targets/simulator)
add_subdirectory(tests)
