# VST3 + Standalone shell around nisyandan_core. JUCE comes from the root CMakeLists (local
# NISYANDAN_JUCE_DIR or pinned fetch).
# PLUGIN IDENTITY: COMPANY_NAME, PLUGIN_MANUFACTURER_CODE, PLUGIN_CODE and BUNDLE_ID feed the VST3
# class ID and the host's saved-project recall. They are frozen like the parameter IDs: never change
# them once a build has been released, or hosts will no longer find plugins in saved projects.
# PLUGIN_CODE is set explicitly (JUCE's default is random per configure). Mirrored in
# Source/core/include/nisyandan/Identity.h and checked by tests/plugin/test_plugin_identity.cpp.
# Not yet checked against other developers' registered codes (Apple's registry is not queryable).
juce_add_plugin(NisyandanPlugin
  COMPANY_NAME "Alter"
  PLUGIN_MANUFACTURER_CODE Altr
  PLUGIN_CODE Nsyd
  PRODUCT_NAME "Nisyandan"
  BUNDLE_ID com.alter.nisyandan
  FORMATS VST3 Standalone
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(NisyandanPlugin PRIVATE
  ParameterLayout.cpp
  ParameterLayout.h
  PluginEditor.cpp
  PluginEditor.h
  PluginProcessor.cpp
  PluginProcessor.h)

target_compile_definitions(NisyandanPlugin PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

# Warnings: JUCE's recommended flags only. project_set_warnings (/WX, -Werror) is for first-party
# code; JUCE module sources compile inside this target.
target_link_libraries(NisyandanPlugin
  PRIVATE
    nisyandan_core
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
