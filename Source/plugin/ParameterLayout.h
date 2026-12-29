#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace nisyandan::plugin {

// State schema history (bump whenever the saved state changes shape; add an ordered migration step in
// NisyandanAudioProcessor::setStateInformation and commit a golden state blob of the released schema):
//   1  bootstrap: no parameters yet, only the schemaVersion plumbing.
inline constexpr int kStateSchemaVersion = 1;

// Must equal the number of parameters registered by createParameterLayout(); the plugin tests verify it
// (update both together). Parameter IDs are permanent API: never rename, reorder or narrow a shipped
// parameter; new ones are appended.
inline constexpr int kTotalParams = 0;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace nisyandan::plugin
