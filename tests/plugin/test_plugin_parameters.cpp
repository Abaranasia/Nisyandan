#include <catch2/catch_test_macros.hpp>

#include "ParameterLayout.h"
#include "PluginTestUtils.h"

using namespace plugintest;
using nisyandan::plugin::kCutoffId;
using nisyandan::plugin::kResonanceId;

namespace {
struct Case {
    const char* text;
    float expected;
};

// The path a host takes for typed text: text -> normalised value -> parameter.
void checkText(const char* id, std::initializer_list<Case> cases)
{
    for (const auto& c : cases) {
        NisyandanAudioProcessor p;
        auto* param = p.getValueTreeState().getParameter(id);
        const float normalised = param->getValueForText(c.text);
        param->setValueNotifyingHost(normalised);
        const float value = getParam(p, id);
        INFO(id << " text '" << c.text << "': normalised " << normalised << ", parameter " << value);
        CHECK(std::isfinite(normalised));
        CHECK(value == c.expected);
    }
}
} // namespace

TEST_CASE("Out-of-range and non-numeric cutoff text stays in range", "[plugin][parameters]")
{
    checkText(kCutoffId, {{"-5", 20.0f}, {"-20000", 20.0f}, {"0", 20.0f}, {"abc", 20.0f}, {"", 20.0f},
                          {"nan", 20.0f}, {"-nan", 20.0f}, {"NaN", 20.0f}, {"30000", 20000.0f}});
}

TEST_CASE("Out-of-range and non-numeric resonance text stays in range", "[plugin][parameters]")
{
    checkText(kResonanceId, {{"-5", 0.0f}, {"0", 0.0f}, {"abc", 0.0f}, {"", 0.0f}, {"nan", 0.0f},
                             {"-nan", 0.0f}, {"NaN", 0.0f}, {"300", 1.0f}});
}

// Legal text keeps JUCE's float parsing, including trailing unit labels.
TEST_CASE("Legal parameter text parses bit-exactly", "[plugin][parameters]")
{
    NisyandanAudioProcessor p;
    auto* cutoff = p.getValueTreeState().getParameter(kCutoffId);
    auto* resonance = p.getValueTreeState().getParameter(kResonanceId);
    for (const char* text : {"20", "123.456", "1000 Hz", "1e3", "19999.9", "20000"})
        CHECK(cutoff->getValueForText(text) == cutoff->convertTo0to1(juce::String(text).getFloatValue()));
    for (const char* text : {"0", "8.86", "33.3 %", "99.99", "100"})
        CHECK(resonance->getValueForText(text)
              == resonance->convertTo0to1(juce::String(text).getFloatValue() / 100.0f));
}
