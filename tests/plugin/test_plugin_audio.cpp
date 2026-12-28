#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

using namespace plugintest;

TEST_CASE("Stereo input passes through bit-exactly at every block size and rate", "[plugin][audio]")
{
    constexpr int kTotal = 8192;
    for (const double rate : kRates) {
        for (const int block : kBlocks) {
            INFO("rate " << rate << ", block " << block);
            NisyandanAudioProcessor p;
            prepare(p, rate, block);
            const auto out = render(p, kTotal, block);
            REQUIRE(out.left.size() == static_cast<std::size_t>(kTotal));
            for (int i = 0; i < kTotal; ++i) {
                REQUIRE(out.left[static_cast<std::size_t>(i)] == testSample(0, i));
                REQUIRE(out.right[static_cast<std::size_t>(i)] == testSample(1, i));
            }
        }
    }
}

TEST_CASE("A zero-length block is a no-op", "[plugin][audio]")
{
    NisyandanAudioProcessor p;
    prepare(p, 48000.0, 512);
    juce::AudioBuffer<float> buffer(2, 0);
    juce::MidiBuffer midi;
    p.processBlock(buffer, midi);
    CHECK(buffer.getNumSamples() == 0);
}

TEST_CASE("Repeated prepareToPlay is idempotent", "[plugin][audio]")
{
    NisyandanAudioProcessor p;
    prepare(p, 44100.0, 256);
    prepare(p, 96000.0, 64);
    prepare(p, 48000.0, 512);
    const auto out = render(p, 1024, 512);
    for (int i = 0; i < 1024; ++i) REQUIRE(out.left[static_cast<std::size_t>(i)] == testSample(0, i));
}

TEST_CASE("Only matching stereo bus layouts are supported", "[plugin][buses]")
{
    NisyandanAudioProcessor p;
    using Set = juce::AudioChannelSet;
    auto layout = [](Set in, Set out) {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add(in);
        l.outputBuses.add(out);
        return l;
    };
    CHECK(p.isBusesLayoutSupported(layout(Set::stereo(), Set::stereo())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::mono(), Set::stereo())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::disabled(), Set::stereo())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::stereo(), Set::mono())));
    CHECK_FALSE(p.isBusesLayoutSupported(layout(Set::create5point1(), Set::create5point1())));
}

TEST_CASE("The editor constructs, sizes itself and destructs", "[plugin][editor]")
{
    NisyandanAudioProcessor p;
    REQUIRE(p.hasEditor());
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() > 0);
    CHECK(editor->getHeight() > 0);
    editor.reset();
    SUCCEED();
}
