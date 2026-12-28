#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace {
const juce::Identifier kSchemaVersionKey{"schemaVersion"};
} // namespace

NisyandanAudioProcessor::NisyandanAudioProcessor()
    : juce::AudioProcessor(BusesProperties()
                               .withInput("Input", juce::AudioChannelSet::stereo(), true)
                               .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "NisyandanState", nisyandan::plugin::createParameterLayout())
{
    apvts_.state.setProperty(kSchemaVersionKey, nisyandan::plugin::kStateSchemaVersion, nullptr);
}

void NisyandanAudioProcessor::prepareToPlay(double /*sampleRate*/, int /*maximumExpectedSamplesPerBlock*/)
{
    // Nothing to prepare yet; core objects will be prepared here (the only place that may allocate).
}

bool NisyandanAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() && layouts.getMainInputChannelSet() == out;
}

void NisyandanAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    // Pass-through: the host's buffer is processed in place. Output channels without a matching input
    // are cleared so no stale host data leaks through.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear(ch, 0, numSamples);
}

juce::AudioProcessorEditor* NisyandanAudioProcessor::createEditor()
{
    return new NisyandanEditor(*this);
}

void NisyandanAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts_.copyState();
    state.setProperty(kSchemaVersionKey, nisyandan::plugin::kStateSchemaVersion, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void NisyandanAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) return;

    // Ordered migrations go here, one step per schema bump: `if (savedVersion < N) migrateToN();`.
    // Unknown or newer versions are loaded best-effort: the APVTS ignores properties it does not know.
    apvts_.replaceState(juce::ValueTree::fromXml(*xml));
    apvts_.state.setProperty(kSchemaVersionKey, nisyandan::plugin::kStateSchemaVersion, nullptr);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NisyandanAudioProcessor();
}
