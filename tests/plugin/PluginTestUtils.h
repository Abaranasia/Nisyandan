#pragma once
// Helpers for the plugin-layer tests. Test code only: allocation is fine here.
#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace plugintest {

inline constexpr double kRates[] = {44100.0, 48000.0, 96000.0};
inline constexpr int kBlocks[] = {1, 7, 512, 4096};

inline void prepare(NisyandanAudioProcessor& p, double sampleRate, int block)
{
    p.setRateAndBufferSizeDetails(sampleRate, block);
    p.prepareToPlay(sampleRate, block);
}

// Parameter access in real (denormalised) units.
inline void setParam(NisyandanAudioProcessor& p, const char* id, float value)
{
    auto* param = p.getValueTreeState().getParameter(id);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

inline float getParam(NisyandanAudioProcessor& p, const char* id)
{
    return p.getValueTreeState().getRawParameterValue(id)->load();
}

struct Rendered {
    std::vector<float> left;
    std::vector<float> right;
};

// Deterministic, non-trivial test signal (distinct per channel) so a pass-through can be checked exactly.
inline float testSample(int channel, int index)
{
    return std::sin(0.01f * static_cast<float>(index) * (channel == 0 ? 1.0f : 1.7f)) * 0.5f;
}

// Feeds `total` samples of the test signal, from index `start`, through the processor in blocks of `block`.
// `right` stays empty for a mono processor.
inline Rendered render(NisyandanAudioProcessor& p, int total, int block, int start = 0)
{
    const int channels = p.getTotalNumOutputChannels();
    Rendered r;
    juce::AudioBuffer<float> buffer(channels, block);
    juce::MidiBuffer midi;
    for (int done = 0; done < total;) {
        const int n = std::min(block, total - done);
        buffer.setSize(channels, n, false, false, true);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < n; ++i) buffer.setSample(ch, i, testSample(ch, start + done + i));
        p.processBlock(buffer, midi);
        r.left.insert(r.left.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + n);
        if (channels > 1) r.right.insert(r.right.end(), buffer.getReadPointer(1), buffer.getReadPointer(1) + n);
        done += n;
    }
    return r;
}

} // namespace plugintest
