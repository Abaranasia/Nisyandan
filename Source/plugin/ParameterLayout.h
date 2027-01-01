#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace nisyandan::plugin {

// State schema history (bump whenever the saved state changes shape; add an ordered migration step in
// NisyandanAudioProcessor::setStateInformation and commit a golden state blob of the released schema):
//   1  bootstrap: no parameters yet, only the schemaVersion plumbing.
//   2  filterCutoff, filterResonance, filterMode.
inline constexpr int kStateSchemaVersion = 2;

// Must equal the number of parameters registered by createParameterLayout(); the plugin tests verify it
// (update both together). Parameter IDs are permanent API: never rename, reorder or narrow a shipped
// parameter; new ones are appended. The filterMode choice list is frozen: its index is the SvfMode value.
inline constexpr int kTotalParams = 3;
inline constexpr const char* kCutoffId = "filterCutoff";
inline constexpr const char* kResonanceId = "filterResonance";
inline constexpr const char* kModeId = "filterMode";

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace nisyandan::plugin
