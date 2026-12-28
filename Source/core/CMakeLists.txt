add_library(nisyandan_core STATIC
  src/Identity.cpp
  src/SvfDesign.cpp)
target_include_directories(nisyandan_core PUBLIC include)
target_compile_features(nisyandan_core PUBLIC cxx_std_17)
project_set_warnings(nisyandan_core)

# The DSP core must stay JUCE-free. The check is deferred to the end of the top-level configure so
# links added after this point are seen too (see cmake/ProjectWarnings.cmake).
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL project_assert_juce_free nisyandan_core)
