cmake_minimum_required(VERSION 3.22)
project(Standel25L15 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(STANDEL_BUILD_PLUGIN "Build the JUCE plugin (downloads JUCE)" ON)
option(STANDEL_BUILD_CLI "Build the offline test/render tool" ON)

# ---- DSP core (no dependencies) ---------------------------------------------
add_library(standel_core STATIC
  core/Circuit.cpp
  core/StandelAmp.cpp)
target_include_directories(standel_core PUBLIC core)
set_target_properties(standel_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(standel_core PRIVATE -O3 -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(STANDEL_BUILD_CLI)
  add_executable(standel_cli tools/standel_cli.cpp)
  target_link_libraries(standel_cli PRIVATE standel_core)
endif()

if(STANDEL_BUILD_PLUGIN)
  add_subdirectory(plugin)
endif()
