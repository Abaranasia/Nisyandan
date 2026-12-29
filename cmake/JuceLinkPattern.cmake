# Single definition of "this link entry looks like JUCE", shared by the configure-time guard
# (project_assert_juce_free in ProjectWarnings.cmake) and the ctest script (CheckNoJuceLinks.cmake).
# Matches target names (juce::..., juce_core, $<TARGET_...:juce...>) and library file names (juce_*.lib).
set(PROJECT_JUCE_LINK_REGEX "(^|[:>])juce|juce_")
