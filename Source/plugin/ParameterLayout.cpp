#include "ParameterLayout.h"

#include <cmath>

namespace nisyandan::plugin {

namespace {
// Exact logarithmic mapping: value = start * (end / start)^proportion.
juce::NormalisableRange<float> logRange(float start, float end)
{
    return {start, end,
            [](float lo, float hi, float proportion) {
                return static_cast<float>(lo * std::pow(static_cast<double>(hi) / lo, static_cast<double>(proportion)));
            },
            [](float lo, float hi, float value) {
                const double p = std::log(static_cast<double>(value) / lo) / std::log(static_cast<double>(hi) / lo);
                return static_cast<float>(juce::jlimit(0.0, 1.0, p)); // rounding and out-of-range input
            }};
}

// JUCE's float parsing, except that "nan" reads as 0 like other non-numeric text: range clamping passes NaN through.
float parseNumber(const juce::String& text)
{
    const float value = text.getFloatValue();
    return std::isnan(value) ? 0.0f : value;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    const auto cutoffText =
        juce::AudioParameterFloatAttributes()
            .withLabel("Hz")
            .withStringFromValueFunction([](float value, int) { return juce::String(value, 1); })
            .withValueFromStringFunction(parseNumber);
    const auto percentText =
        juce::AudioParameterFloatAttributes()
            .withLabel("%")
            .withStringFromValueFunction([](float value, int) { return juce::String(value * 100.0f, 1); })
            .withValueFromStringFunction([](const juce::String& text) { return parseNumber(text) / 100.0f; });
    const auto rateText =
        juce::AudioParameterFloatAttributes()
            .withLabel("Hz")
            .withStringFromValueFunction([](float value, int) { return juce::String(value, 2); })
            .withValueFromStringFunction(parseNumber);
    const auto octaveText =
        juce::AudioParameterFloatAttributes()
            .withLabel("oct")
            .withStringFromValueFunction([](float value, int) { return juce::String(value, 2); })
            .withValueFromStringFunction(parseNumber);

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<Float>(juce::ParameterID{kCutoffId, 1}, "Cutoff", logRange(20.0f, 20000.0f), 1000.0f,
                                       cutoffText),
               std::make_unique<Float>(juce::ParameterID{kResonanceId, 1}, "Resonance",
                                       juce::NormalisableRange<float>{0.0f, 1.0f}, 0.0886f, percentText),
               std::make_unique<juce::AudioParameterChoice>(
                   juce::ParameterID{kModeId, 1}, "Mode",
                   juce::StringArray{"Low Pass", "High Pass", "Band Pass", "Notch", "Peak", "All Pass"}, 0));

    const juce::StringArray shapes{"Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Sample & Hold"};
    int number = 0;
    for (const LfoIds& ids : kLfoIds) {
        const juce::String name = "LFO " + juce::String(++number) + " ";
        // Linear depth ranges, so that the default is exactly 0 (no modulation).
        layout.add(std::make_unique<Float>(juce::ParameterID{ids.rate, 2}, name + "Rate", logRange(0.01f, 50.0f), 1.0f,
                                           rateText),
                   std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids.shape, 2}, name + "Shape",
                                                                shapes, 0),
                   std::make_unique<Float>(juce::ParameterID{ids.cutoffDepth, 2}, name + "Cutoff Depth",
                                           juce::NormalisableRange<float>{-8.0f, 8.0f}, 0.0f, octaveText),
                   std::make_unique<Float>(juce::ParameterID{ids.resonanceDepth, 2}, name + "Resonance Depth",
                                           juce::NormalisableRange<float>{-1.0f, 1.0f}, 0.0f, percentText));
    }
    return layout;
}

} // namespace nisyandan::plugin
