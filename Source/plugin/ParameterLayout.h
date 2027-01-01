#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace nisyandan::plugin {

// State schema history (bump whenever the saved state changes shape; add an ordered migration step in
// NisyandanAudioProcessor::setStateInformation and commit a golden state blob of the released schema):
//   1  bootstrap: no parameters yet, only the schemaVersion plumbing.
//   2  filterCutoff, filterResonance, filterMode.
//   3  adds lfo1Rate, lfo1Shape, lfo1CutoffDepth, lfo1ResonanceDepth and the same four for lfo2.
inline constexpr int kStateSchemaVersion = 3;

// Must equal the number of parameters registered by createParameterLayout(); the plugin tests verify it
// (update both together). Parameter IDs are permanent API: never rename, reorder or narrow a shipped
// parameter; new ones are appended. The choice lists are frozen: a filterMode index is the SvfMode value and an
// lfo shape index is the LfoShape value.
inline constexpr int kTotalParams = 11;
inline constexpr const char* kCutoffId = "filterCutoff";
inline constexpr const char* kResonanceId = "filterResonance";
inline constexpr const char* kModeId = "filterMode";

struct LfoIds {
    const char* rate;
    const char* shape;
    const char* cutoffDepth;
    const char* resonanceDepth;
};
// Registered in this order, after the filter parameters, with versionHint 2.
inline constexpr LfoIds kLfoIds[] = {{"lfo1Rate", "lfo1Shape", "lfo1CutoffDepth", "lfo1ResonanceDepth"},
                                     {"lfo2Rate", "lfo2Shape", "lfo2CutoffDepth", "lfo2ResonanceDepth"}};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace nisyandan::plugin
