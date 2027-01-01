#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <nisyandan/FilterEngine.h>

#include <atomic>
#include <iterator>

#include "ParameterLayout.h"

// Thin adapter between the host and nisyandan_core: a mono or stereo filter effect.
class NisyandanAudioProcessor : public juce::AudioProcessor {
public:
    NisyandanAudioProcessor();

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine_.reset(); }
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    // 20 Hz at Q 25 rings for about 2.75 s before it is 60 dB down.
    double getTailLengthSeconds() const override { return 3.0; }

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
    // Cached once; read with relaxed loads on the audio thread.
    const std::atomic<float>* const cutoff_;
    const std::atomic<float>* const resonance_;
    const std::atomic<float>* const mode_;
    struct LfoValues {
        const std::atomic<float>*rate, *shape, *cutoffDepth, *resonanceDepth;
    };
    static LfoValues lfoValues(const juce::AudioProcessorValueTreeState& apvts, const nisyandan::plugin::LfoIds& ids);
    const LfoValues lfos_[nisyandan::FilterModulation::kNumLfos];
    nisyandan::FilterEngine engine_;
    static_assert(std::size(nisyandan::plugin::kLfoIds) == nisyandan::FilterModulation::kNumLfos);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NisyandanAudioProcessor)
};
