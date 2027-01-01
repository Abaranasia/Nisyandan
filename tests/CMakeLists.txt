# Catch2 is fetched at a pinned commit by default so every build uses the same bytes. An
# installed Catch2 is never picked up implicitly (no FIND_PACKAGE_ARGS). Offline options:
#   -DFETCHCONTENT_SOURCE_DIR_CATCH2=<path>      use a local checkout (honoured by FetchContent)
#   -DNISYANDAN_USE_SYSTEM_CATCH2=ON             explicitly opt in to an installed Catch2 3.x
option(NISYANDAN_USE_SYSTEM_CATCH2 "Use an installed Catch2 3.x instead of the pinned fetch" OFF)

if(NISYANDAN_USE_SYSTEM_CATCH2)
  # GLOBAL: the imported Catch2 targets must also be visible to tests/plugin, which is added from the
  # root directory and so is not a child scope of this one.
  find_package(Catch2 3 REQUIRED GLOBAL)
else()
  include(FetchContent)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    # v3.8.1, pinned to the commit SHA so a moved tag cannot change the build.
    GIT_TAG        2b60af89e23d28eefc081bc930831ee9d45ea58b
    SYSTEM)
  FetchContent_MakeAvailable(Catch2)
endif()

# catch_discover_tests lives in Catch.cmake: shipped in extras/ of a source tree; an installed
# package already makes it available through find_package.
if(catch2_SOURCE_DIR)
  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()
include(Catch)

add_executable(nisyandan_tests
  test_adsr.cpp
  test_filter_engine.cpp
  test_filter_modulation.cpp
  test_identity.cpp
  test_lfo.cpp
  test_param_smoother.cpp
  test_svf_design.cpp
  test_svf_filter.cpp
  test_svf_response.cpp)
target_include_directories(nisyandan_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
find_package(Threads REQUIRED)
target_link_libraries(nisyandan_tests PRIVATE nisyandan_core Catch2::Catch2WithMain Threads::Threads)
project_set_warnings(nisyandan_tests)
catch_discover_tests(nisyandan_tests)

# Guard: the core must link no JUCE target. The configure-time check lives in Source/core/CMakeLists.txt;
# this ctest re-checks the final link line from the generated build.
add_test(NAME core_links_no_juce
  COMMAND ${CMAKE_COMMAND}
    -DCORE_NAME=nisyandan_core
    "-DLIBS=$<TARGET_PROPERTY:nisyandan_core,LINK_LIBRARIES>;$<TARGET_PROPERTY:nisyandan_core,INTERFACE_LINK_LIBRARIES>"
    -P ${CMAKE_SOURCE_DIR}/cmake/CheckNoJuceLinks.cmake)

# Guard: a fast-math consumer of any public maths header must fail to compile with a NISYANDAN_FP_GUARD error.
# Each probe is a one-include translation unit, excluded from `all`; its ctest builds it and requires the message.
foreach(_header SvfFilter ParamSmoother Lfo Adsr FilterModulation)
  set(_probe nisyandan_fp_probe_${_header})
  file(CONFIGURE OUTPUT ${_probe}.cpp CONTENT "#include <nisyandan/${_header}.h>\n")
  add_library(${_probe} OBJECT EXCLUDE_FROM_ALL ${CMAKE_CURRENT_BINARY_DIR}/${_probe}.cpp)
  target_link_libraries(${_probe} PRIVATE nisyandan_core)
  if(MSVC)
    target_compile_options(${_probe} PRIVATE /fp:fast)
  else()
    target_compile_options(${_probe} PRIVATE -ffast-math)
  endif()
  add_test(NAME fp_guard_${_header}
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --config $<CONFIG> --target ${_probe})
  # RESOURCE_LOCK: the probes share one build tree, so `ctest -j` must not build them at the same time.
  set_tests_properties(fp_guard_${_header} PROPERTIES
    PASS_REGULAR_EXPRESSION "NISYANDAN_FP_GUARD" RESOURCE_LOCK nisyandan_build_tree)
endforeach()
