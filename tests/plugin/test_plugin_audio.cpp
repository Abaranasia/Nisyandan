#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

#include <nisyandan/FilterEngine.h>

using namespace plugintest;

namespace {
juce::AudioProcessor::BusesLayout layout(juce::AudioChannelSet in, juce::AudioChannelSet out)
{
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(in);
    l.outputBuses.add(out);
    return l;
}

// The expected output: a core engine fed the processor's current parameter values, run over the test signal.
void runEngine(nisyandan::FilterEngine& engine, NisyandanAudioProcessor& p, Rendered& r, int start, int total)
{
    engine.setParams({getParam(p, "filterCutoff"), getParam(p, "filterResonance"),
                      static_cast<nisyandan::SvfMode>(juce::roundToInt(getParam(p, "filterMode")))});
    const int channels = p.getTotalNumOutputChannels();
    std::vector<float> data[2];
    float* pointers[2] = {};
    for (int ch = 0; ch < channels; ++ch) {
        for (int i = 0; i < total; ++i) data[ch].push_back(testSample(ch, start + i));
        pointers[ch] = data[ch].data();
    }
    engine.process(pointers, channels, total);
    r.left.insert(r.left.end(), data[0].begin(), data[0].end());
    r.right.insert(r.right.end(), data[1].begin(), data[1].end());
}
} // namespace

TEST_CASE("Output equals the core engine for mono and stereo, at any block size and rate", "[plugin][audio]")
{
    constexpr int kHalf = 4096;
    for (const auto& set : {juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()}) {
        for (const double rate : kRates) {
            for (const int block : kBlocks) {
                INFO("channels " << set.size() << ", rate " << rate << ", block " << block);
                NisyandanAudioProcessor p;
                REQUIRE(p.setBusesLayout(layout(set, set)));
                setParam(p, "filterCutoff", 250.0f);
                setParam(p, "filterResonance", 0.8f);
                setParam(p, "filterMode", 1.0f);
                prepare(p, rate, 512); // block 4096 is larger than prepared

                nisyandan::FilterEngine engine;
                engine.prepare(rate);
                Rendered expected;
                auto out = render(p, kHalf, block);
                runEngine(engine, p, expected, 0, kHalf);

                setParam(p, "filterCutoff", 3000.0f); // automation between blocks
                setParam(p, "filterMode", 4.0f);
                const auto rest = render(p, kHalf, block, kHalf);
                runEngine(engine, p, expected, kHalf, kHalf);
                out.left.insert(out.left.end(), rest.left.begin(), rest.left.end());
                out.right.insert(out.right.end(), rest.right.begin(), rest.right.end());

                REQUIRE(out.left.size() == static_cast<std::size_t>(2 * kHalf));
                REQUIRE(out.left == expected.left);
                REQUIRE(out.right == expected.right);
                REQUIRE(out.left[100] != testSample(0, 100)); // it does filter
            }
        }
    }
}

TEST_CASE("A zero-length block is a no-op", "[plugin][audio]")
{
    NisyandanAudioProcessor p;
    setParam(p, "filterResonance", 0.8f);
    prepare(p, 48000.0, 512);
    nisyandan::FilterEngine engine; // never sees the empty block
    engine.prepare(48000.0);
    Rendered expected;
    auto out = render(p, 100, 100); // ends mid-cell, with the filter ringing
    runEngine(engine, p, expected, 0, 100);

    setParam(p, "filterCutoff", 3000.0f);
    juce::AudioBuffer<float> empty(2, 0);
    juce::MidiBuffer midi;
    p.processBlock(empty, midi);

    const auto rest = render(p, 924, 512, 100);
    runEngine(engine, p, expected, 100, 924);
    out.left.insert(out.left.end(), rest.left.begin(), rest.left.end());
    out.right.insert(out.right.end(), rest.right.begin(), rest.right.end());

    CHECK(out.left == expected.left);
    CHECK(out.right == expected.right);
}

TEST_CASE("Repeated prepareToPlay behaves like a single one", "[plugin][audio]")
{
    NisyandanAudioProcessor p;
    prepare(p, 44100.0, 256);
    render(p, 512, 256);
    prepare(p, 96000.0, 64);
    prepare(p, 48000.0, 512);

    nisyandan::FilterEngine engine;
    engine.prepare(48000.0);
    Rendered expected;
    runEngine(engine, p, expected, 0, 1024);
    CHECK(render(p, 1024, 512).left == expected.left);
}

TEST_CASE("Only matching mono or stereo bus layouts are supported, with no latency", "[plugin][buses]")
{
    NisyandanAudioProcessor p;
    using Set = juce::AudioChannelSet;
    CHECK(p.isBusesLayoutSupported(layout(Set::mono(), Set::mono())));
    CHECK(p.isBusesLayoutSupported(layout(Set::stereo(), Set::stereo())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::mono(), Set::stereo())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::stereo(), Set::mono())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::disabled(), Set::stereo())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::disabled(), Set::disabled())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::create5point1(), Set::create5point1())));
    prepare(p, 48000.0, 512);
    CHECK(p.getLatencySamples() == 0);
}

TEST_CASE("Reset clears the filter history and the tail is 3 seconds", "[plugin][audio]")
{
    NisyandanAudioProcessor p;
    setParam(p, "filterResonance", 1.0f);
    prepare(p, 48000.0, 512);
    CHECK(p.getTailLengthSeconds() == 3.0);

    const auto silencePeak = [&p] {
        juce::AudioBuffer<float> buffer(2, 512);
        buffer.clear();
        juce::MidiBuffer midi;
        p.processBlock(buffer, midi);
        return buffer.getMagnitude(0, 512);
    };
    render(p, 2048, 512);
    CHECK(silencePeak() > 0.01f); // ringing
    p.reset();
    CHECK(silencePeak() == 0.0f);
}

TEST_CASE("The editor is a generic editor with a control per parameter", "[plugin][editor]")
{
    NisyandanAudioProcessor p;
    REQUIRE(p.hasEditor());
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    REQUIRE(dynamic_cast<juce::GenericAudioProcessorEditor*>(editor.get()) != nullptr);

    int sliders = 0, combos = 0;
    const std::function<void(const juce::Component&)> count = [&](const juce::Component& c) {
        sliders += dynamic_cast<const juce::Slider*>(&c) != nullptr ? 1 : 0;
        combos += dynamic_cast<const juce::ComboBox*>(&c) != nullptr ? 1 : 0;
        for (const auto* child : c.getChildren()) count(*child);
    };
    count(*editor);
    CHECK(sliders == 2);
    CHECK(combos == 1);
}
