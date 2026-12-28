#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include "ParameterLayout.h"

// Thin adapter between the host and nisyandan_core. For now it is a stereo pass-through effect.
class NisyandanAudioProcessor : public juce::AudioProcessor {
public:
    NisyandanAudioProcessor();

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    // Hosts list programs by name and the VST3 validator rejects an empty one, so the one program is named.
    const juce::String getProgramName(int index) override { return index == 0 ? "Default" : juce::String(); }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // The single parameter tree. UI-only state (zoom, tabs) must NOT live here.
    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts_; }

private:
    juce::AudioProcessorValueTreeState apvts_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NisyandanAudioProcessor)
};
