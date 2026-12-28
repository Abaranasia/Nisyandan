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

struct Rendered {
    std::vector<float> left;
    std::vector<float> right;
};

// Deterministic, non-trivial test signal (distinct per channel) so a pass-through can be checked exactly.
inline float testSample(int channel, int index)
{
    return std::sin(0.01f * static_cast<float>(index) * (channel == 0 ? 1.0f : 1.7f)) * 0.5f;
}

// Feeds `total` samples of the test signal through the stereo processor in blocks of `block`.
inline Rendered render(NisyandanAudioProcessor& p, int total, int block)
{
    Rendered r;
    juce::AudioBuffer<float> buffer(2, block);
    juce::MidiBuffer midi;
    for (int done = 0; done < total;) {
        const int n = std::min(block, total - done);
        buffer.setSize(2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i) buffer.setSample(ch, i, testSample(ch, done + i));
        p.processBlock(buffer, midi);
        r.left.insert(r.left.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + n);
        r.right.insert(r.right.end(), buffer.getReadPointer(1), buffer.getReadPointer(1) + n);
        done += n;
    }
    return r;
}

} // namespace plugintest
