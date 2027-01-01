# Plugin-layer tests (opt-in: only reached when NISYANDAN_BUILD_PLUGIN=ON). Catch2 (already used by
# the core tests; its targets and catch_discover_tests come from tests/CMakeLists.txt) drives them; the test exe links the plugin's shared-code target, so it exercises the
# real AudioProcessor, APVTS layout and editor. A listener in plugin_test_main.cpp initialises JUCE.
add_executable(NisyandanPluginTests
  plugin_test_main.cpp
  test_plugin_identity.cpp
  test_plugin_state.cpp
  test_plugin_audio.cpp
  test_plugin_parameters.cpp)
target_include_directories(NisyandanPluginTests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_SOURCE_DIR}/Source/plugin)
target_compile_definitions(NisyandanPluginTests PRIVATE
  NISYANDAN_GOLDEN_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
# First-party warning flags (/WX) are not applied: JUCE headers are included here. JUCE's recommended
# warning flags come in through NisyandanPlugin.
# NisyandanPlugin links the JUCE modules PRIVATE, so the test exe links them itself for the headers.
target_link_libraries(NisyandanPluginTests PRIVATE
  NisyandanPlugin
  nisyandan_core
  juce::juce_audio_utils
  juce::juce_recommended_config_flags
  juce::juce_recommended_warning_flags
  Catch2::Catch2WithMain)
catch_discover_tests(NisyandanPluginTests TEST_PREFIX "plugin: ")
