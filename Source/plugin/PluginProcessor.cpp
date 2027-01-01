#include "PluginProcessor.h"

#include <cmath>

namespace {
const juce::Identifier kSchemaVersionKey{"schemaVersion"};

// Stamps the current schema version unless the state carries a newer one (loaded best-effort from a
// newer build): a newer stamp is kept so a later save never claims it conforms to this schema.
void stampSchemaVersion(juce::ValueTree& state)
{
    const int saved = static_cast<int>(state.getProperty(kSchemaVersionKey, 0));
    if (saved <= nisyandan::plugin::kStateSchemaVersion)
        state.setProperty(kSchemaVersionKey, nisyandan::plugin::kStateSchemaVersion, nullptr);
}
// Makes every parameter entry of a loaded state finite and legal before the APVTS sees it: a non-finite value is
// dropped (the default applies), anything else is snapped into the parameter's range.
void sanitise(juce::ValueTree& state, const juce::AudioProcessorValueTreeState& apvts)
{
    for (auto child : state) {
        const auto* param = apvts.getParameter(child.getProperty("id").toString());
        if (param == nullptr || !child.hasProperty("value")) continue;
        const float value = static_cast<float>(child.getProperty("value"));
        if (std::isfinite(value))
            child.setProperty("value", param->getNormalisableRange().snapToLegalValue(value), nullptr);
        else
            child.removeProperty("value", nullptr);
    }
}
} // namespace

NisyandanAudioProcessor::LfoValues NisyandanAudioProcessor::lfoValues(
    const juce::AudioProcessorValueTreeState& apvts, const nisyandan::plugin::LfoIds& ids)
{
    return {apvts.getRawParameterValue(ids.rate), apvts.getRawParameterValue(ids.shape),
            apvts.getRawParameterValue(ids.cutoffDepth), apvts.getRawParameterValue(ids.resonanceDepth)};
}

NisyandanAudioProcessor::NisyandanAudioProcessor()
    : juce::AudioProcessor(BusesProperties()
                               .withInput("Input", juce::AudioChannelSet::stereo(), true)
                               .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "NisyandanState", nisyandan::plugin::createParameterLayout()),
      cutoff_(apvts_.getRawParameterValue(nisyandan::plugin::kCutoffId)),
      resonance_(apvts_.getRawParameterValue(nisyandan::plugin::kResonanceId)),
      mode_(apvts_.getRawParameterValue(nisyandan::plugin::kModeId)),
      lfos_{lfoValues(apvts_, nisyandan::plugin::kLfoIds[0]), lfoValues(apvts_, nisyandan::plugin::kLfoIds[1])}
{
    apvts_.state.setProperty(kSchemaVersionKey, nisyandan::plugin::kStateSchemaVersion, nullptr);
}

void NisyandanAudioProcessor::prepareToPlay(double sampleRate, int /*maximumExpectedSamplesPerBlock*/)
{
    engine_.prepare(sampleRate); // the engine needs no block-size buffers
}

bool NisyandanAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && layouts.getMainInputChannelSet() == out;
}

void NisyandanAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    constexpr auto relaxed = std::memory_order_relaxed;
    engine_.setParams({cutoff_->load(relaxed), resonance_->load(relaxed),
                       static_cast<nisyandan::SvfMode>(juce::roundToInt(mode_->load(relaxed)))});
    nisyandan::ModulationParams modulation;
    for (int i = 0; i < nisyandan::FilterModulation::kNumLfos; ++i) {
        const LfoValues& in = lfos_[i];
        modulation.lfo[i] = {in.rate->load(relaxed), in.cutoffDepth->load(relaxed), in.resonanceDepth->load(relaxed),
                             static_cast<nisyandan::LfoShape>(juce::roundToInt(in.shape->load(relaxed)))};
    }
    engine_.setModulation(modulation);
    // Only matching in/out layouts are accepted, so every buffer channel carries input.
    engine_.process(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), numSamples);
}

juce::AudioProcessorEditor* NisyandanAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

void NisyandanAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts_.copyState();
    stampSchemaVersion(state);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void NisyandanAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) return;

    auto loaded = juce::ValueTree::fromXml(*xml);
    // Ordered migrations go here, one step per schema bump: `if (savedVersion < N) migrateToN();`.
    // v1 -> v2 has no data step: v1 saved no parameters and the APVTS gives missing ones their defaults.
    // v2 -> v3 has no data step either: the LFO parameters are new, and their defaults do not modulate.
    // Newer versions are loaded best-effort (the APVTS ignores properties it does not know) and keep
    // their saved version; older ones are migrated and then stamped current.
    sanitise(loaded, apvts_);
    apvts_.replaceState(loaded);
    auto state = apvts_.state;
    stampSchemaVersion(state);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NisyandanAudioProcessor();
}
