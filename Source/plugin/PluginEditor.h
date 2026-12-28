#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

class NisyandanEditor : public juce::AudioProcessorEditor {
public:
    explicit NisyandanEditor(NisyandanAudioProcessor& processor);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NisyandanEditor)
};
