cmake_minimum_required(VERSION 3.25)
project(Nisyandan VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(ProjectWarnings)
project_enable_sanitizers_option(NISYANDAN) # adds the NISYANDAN_SANITIZE option (clang/gcc only)

enable_testing()
add_subdirectory(Source/core)
add_subdirectory(tests)

# Opt-in JUCE plugin (VST3 + Standalone). OFF by default: the default build stays CXX-only and
# JUCE-free. Use a separate build directory (e.g. build-plugin) when turning this on.
option(NISYANDAN_BUILD_PLUGIN "Build the JUCE VST3 + Standalone plugin (pinned JUCE fetch, or a local JUCE via NISYANDAN_JUCE_DIR)" OFF)
# Empty by default: the pinned JUCE download is used. A local checkout is opt-in (and bypasses the pin).
set(NISYANDAN_JUCE_DIR "" CACHE PATH
  "Optional path to a local JUCE checkout (bypasses the pin; empty = use the pinned download)")
set(PROJECT_PREFIX NISYANDAN)
include(JucePin) # NISYANDAN_JUCE_VERSION, NISYANDAN_JUCE_SHA, NISYANDAN_JUCE_SHA256
option(NISYANDAN_JUCE_FETCH "Download pinned JUCE ${NISYANDAN_JUCE_VERSION} when NISYANDAN_JUCE_DIR is empty or has no JUCE" ON)
if(NISYANDAN_BUILD_PLUGIN)
  if(NISYANDAN_JUCE_DIR AND EXISTS "${NISYANDAN_JUCE_DIR}/CMakeLists.txt")
    set(_nisyandan_juce_src "${NISYANDAN_JUCE_DIR}")
    message(WARNING "Nisyandan: using local JUCE at '${NISYANDAN_JUCE_DIR}', which bypasses the pinned "
      "JUCE ${NISYANDAN_JUCE_VERSION} (${NISYANDAN_JUCE_SHA}) and is not verified against it. "
      "Leave NISYANDAN_JUCE_DIR empty to use the pinned download.")
  elseif(NISYANDAN_JUCE_FETCH)
    message(STATUS "Nisyandan: fetching pinned JUCE ${NISYANDAN_JUCE_VERSION} "
      "(${NISYANDAN_JUCE_SHA}). On failure set -DNISYANDAN_JUCE_DIR=<JUCE checkout> "
      "or -DNISYANDAN_JUCE_FETCH=OFF.")
    include(FetchContent)
    FetchContent_Declare(juce
      URL https://github.com/juce-framework/JUCE/archive/${NISYANDAN_JUCE_SHA}.tar.gz
      URL_HASH SHA256=${NISYANDAN_JUCE_SHA256}
      SOURCE_SUBDIR nisyandan-download-only) # no CMakeLists.txt there: download only, no add_subdirectory
    FetchContent_MakeAvailable(juce)
    if(NOT EXISTS "${juce_SOURCE_DIR}/CMakeLists.txt")
      message(FATAL_ERROR "Nisyandan: fetched JUCE not available at '${juce_SOURCE_DIR}' (offline, "
        "FETCHCONTENT_FULLY_DISCONNECTED, or FETCHCONTENT_* override?). "
        "Set -DNISYANDAN_JUCE_DIR=<JUCE checkout> or -DNISYANDAN_JUCE_FETCH=OFF.")
    endif()
    set(_nisyandan_juce_src "${juce_SOURCE_DIR}")
  else()
    message(FATAL_ERROR
      "NISYANDAN_JUCE_DIR='${NISYANDAN_JUCE_DIR}' is empty or has no JUCE CMakeLists.txt and "
      "NISYANDAN_JUCE_FETCH=OFF. Set -DNISYANDAN_JUCE_DIR=<path to a JUCE checkout>, "
      "or set NISYANDAN_JUCE_FETCH=ON, or leave NISYANDAN_BUILD_PLUGIN=OFF.")
  endif()
  enable_language(C) # JUCE's CMake requires the C language to be enabled
  add_subdirectory("${_nisyandan_juce_src}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
  add_subdirectory(Source/plugin EXCLUDE_FROM_ALL)
  # Plugin-layer Catch2 tests; build with `--target nisyandan_plugin_tests`, then run ctest.
  add_subdirectory(tests/plugin EXCLUDE_FROM_ALL)
  add_custom_target(nisyandan_plugin_tests DEPENDS NisyandanPluginTests)
  # Not part of `all`. Also makes the excluded plugin targets visible to Visual Studio solutions,
  # which otherwise drop them and break `cmake --build --target NisyandanPlugin_VST3`.
  add_custom_target(nisyandan_plugin DEPENDS NisyandanPlugin_VST3 NisyandanPlugin_Standalone)
endif()
