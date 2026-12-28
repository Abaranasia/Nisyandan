#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

namespace np = nisyandan::plugin;

namespace {
juce::MemoryBlock saveState(NisyandanAudioProcessor& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    return mb;
}

int schemaOf(NisyandanAudioProcessor& p)
{
    return static_cast<int>(p.getValueTreeState().state.getProperty("schemaVersion", -1));
}
} // namespace

TEST_CASE("The parameter layout is empty for the bootstrap", "[plugin][params]")
{
    NisyandanAudioProcessor p;
    CHECK(np::kTotalParams == 0);
    CHECK(p.getParameters().size() == np::kTotalParams);
}

TEST_CASE("A fresh processor carries the current schema version", "[plugin][state]")
{
    NisyandanAudioProcessor p;
    CHECK(np::kStateSchemaVersion == 1);
    CHECK(schemaOf(p) == np::kStateSchemaVersion);
}

TEST_CASE("State round-trips and keeps the schema version", "[plugin][state]")
{
    NisyandanAudioProcessor a;
    const auto saved = saveState(a);
    REQUIRE(saved.getSize() > 0);

    const auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->hasTagName("NisyandanState"));
    CHECK(xml->getIntAttribute("schemaVersion", -1) == np::kStateSchemaVersion);

    NisyandanAudioProcessor b;
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(schemaOf(b) == np::kStateSchemaVersion);
    CHECK(saveState(b) == saved); // saving the restored processor reproduces the blob
}

namespace {
juce::MemoryBlock blobWithVersion(int version)
{
    NisyandanAudioProcessor a;
    const auto saved = saveState(a);
    auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    xml->setAttribute("schemaVersion", version);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(*xml, blob);
    return blob;
}
} // namespace

TEST_CASE("An older schema version loads and is migrated to the current one", "[plugin][state]")
{
    const auto blob = blobWithVersion(0);
    NisyandanAudioProcessor b;
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(schemaOf(b) == np::kStateSchemaVersion);
}

TEST_CASE("A newer schema version loads best-effort but is not re-stamped as current", "[plugin][state]")
{
    const auto blob = blobWithVersion(99);
    NisyandanAudioProcessor b;
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(schemaOf(b) == 99);

    // Saving again must not claim the state conforms to the current schema.
    const auto resaved = saveState(b);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(resaved.getData(), static_cast<int>(resaved.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", -1) == 99);
}

TEST_CASE("Empty, null, malformed and foreign state is ignored without crashing", "[plugin][state]")
{
    NisyandanAudioProcessor p;
    p.setStateInformation(nullptr, 0);
    p.setStateInformation(nullptr, 16);
    const char byte = 'x';
    p.setStateInformation(&byte, 0);
    p.setStateInformation(&byte, -5);

    unsigned char garbage[64];
    for (std::size_t i = 0; i < sizeof(garbage); ++i) garbage[i] = static_cast<unsigned char>(i * 37u + 11u);
    p.setStateInformation(garbage, static_cast<int>(sizeof(garbage)));

    juce::XmlElement foreign("SomeOtherPlugin");
    foreign.setAttribute("schemaVersion", 7);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(foreign, blob);
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));

    const juce::String text = "<NisyandanState/>"; // right tag but not the binary-wrapped format
    p.setStateInformation(text.toRawUTF8(), static_cast<int>(text.getNumBytesAsUTF8()));

    CHECK(schemaOf(p) == np::kStateSchemaVersion);
    CHECK(p.getParameters().size() == np::kTotalParams);
}
