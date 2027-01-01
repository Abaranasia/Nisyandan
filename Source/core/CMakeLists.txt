add_library(nisyandan_core STATIC
  src/FilterEngine.cpp
  src/Identity.cpp
  src/SvfDesign.cpp)
target_include_directories(nisyandan_core PUBLIC include)
target_compile_features(nisyandan_core PUBLIC cxx_std_17)
project_set_warnings(nisyandan_core)

# No fused multiply-add in core code, here or in any consumer (PUBLIC): contraction changes results between builds.
# MSVC cl needs no flag (/fp:precise, the default, does not contract from VS 2022 on; FpGuard.h rejects older ones).
if(NOT MSVC)
  target_compile_options(nisyandan_core PUBLIC -ffp-contract=off)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang") # clang-cl
  target_compile_options(nisyandan_core PUBLIC /clang:-ffp-contract=off)
endif()

# The DSP core must stay JUCE-free. The check is deferred to the end of the top-level configure so
# links added after this point are seen too (see cmake/ProjectWarnings.cmake).
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL project_assert_juce_free nisyandan_core)
