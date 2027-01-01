#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nisyandan/SvfDesign.h>

#include "PluginTestUtils.h"

namespace np = nisyandan::plugin;

namespace {
using namespace plugintest;
using Catch::Approx;

juce::MemoryBlock saveState(NisyandanAudioProcessor& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    return mb;
}

void load(NisyandanAudioProcessor& p, const juce::MemoryBlock& blob)
{
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
}

std::unique_ptr<juce::XmlElement> parse(const juce::MemoryBlock& blob)
{
    return juce::AudioProcessor::getXmlFromBinary(blob.getData(), static_cast<int>(blob.getSize()));
}

// A state blob in the APVTS format with exactly the given parameter entries.
juce::MemoryBlock stateBlob(int version, std::initializer_list<std::pair<const char*, const char*>> values)
{
    juce::XmlElement xml("NisyandanState");
    xml.setAttribute("schemaVersion", version);
    for (const auto& [id, value] : values) {
        auto* child = xml.createNewChildElement("PARAM");
        child->setAttribute("id", id);
        child->setAttribute("value", value);
    }
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);
    return blob;
}

juce::MemoryBlock golden(int version)
{
    const auto file = juce::File(NISYANDAN_GOLDEN_SOURCE_DIR).getChildFile("state_v" + juce::String(version) + ".bin");
    juce::MemoryBlock blob;
    REQUIRE(file.loadFileAsData(blob));
    return blob;
}

struct LfoValues {
    float rate, shape, cutoffDepth, resonanceDepth;
};
struct Lfos {
    LfoValues one, two;
};
constexpr Lfos kDefaultLfos{{1.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}};
constexpr Lfos kNonDefaultLfos{{3.5f, 2.0f, 2.5f, -0.25f}, {12.5f, 5.0f, -4.0f, 0.75f}};

void setNonDefaults(NisyandanAudioProcessor& p)
{
    setParam(p, "filterCutoff", 2500.0f);
    setParam(p, "filterResonance", 0.5f);
    setParam(p, "filterMode", 3.0f); // Notch
    setParam(p, "lfo1Rate", kNonDefaultLfos.one.rate);
    setParam(p, "lfo1Shape", kNonDefaultLfos.one.shape);
    setParam(p, "lfo1CutoffDepth", kNonDefaultLfos.one.cutoffDepth);
    setParam(p, "lfo1ResonanceDepth", kNonDefaultLfos.one.resonanceDepth);
    setParam(p, "lfo2Rate", kNonDefaultLfos.two.rate);
    setParam(p, "lfo2Shape", kNonDefaultLfos.two.shape);
    setParam(p, "lfo2CutoffDepth", kNonDefaultLfos.two.cutoffDepth);
    setParam(p, "lfo2ResonanceDepth", kNonDefaultLfos.two.resonanceDepth);
}

void checkValues(NisyandanAudioProcessor& p, float cutoff, float resonance, int mode, const Lfos& lfos = kDefaultLfos)
{
    CHECK(getParam(p, "filterCutoff") == Approx(cutoff));
    CHECK(getParam(p, "filterResonance") == Approx(resonance).margin(1e-6));
    CHECK(getParam(p, "filterMode") == static_cast<float>(mode));
    CHECK(getParam(p, "lfo1Rate") == Approx(lfos.one.rate));
    CHECK(getParam(p, "lfo1Shape") == lfos.one.shape);
    CHECK(getParam(p, "lfo1CutoffDepth") == Approx(lfos.one.cutoffDepth).margin(1e-6));
    CHECK(getParam(p, "lfo1ResonanceDepth") == Approx(lfos.one.resonanceDepth).margin(1e-6));
    CHECK(getParam(p, "lfo2Rate") == Approx(lfos.two.rate));
    CHECK(getParam(p, "lfo2Shape") == lfos.two.shape);
    CHECK(getParam(p, "lfo2CutoffDepth") == Approx(lfos.two.cutoffDepth).margin(1e-6));
    CHECK(getParam(p, "lfo2ResonanceDepth") == Approx(lfos.two.resonanceDepth).margin(1e-6));
}

int schemaOf(NisyandanAudioProcessor& p)
{
    return static_cast<int>(p.getValueTreeState().state.getProperty("schemaVersion", -1));
}
} // namespace

TEST_CASE("The layout is the eleven permanent parameters in order", "[plugin][params]")
{
    NisyandanAudioProcessor p;
    const auto& params = p.getParameters();
    CHECK(np::kTotalParams == 11);
    REQUIRE(params.size() == 11);

    struct Row {
        const char* id;
        int hint;
        float start, end, defaultValue;
    };
    const Row rows[] = {{"filterCutoff", 1, 20.0f, 20000.0f, 1000.0f},
                        {"filterResonance", 1, 0.0f, 1.0f, 0.0886f},
                        {"filterMode", 1, 0.0f, 5.0f, 0.0f},
                        {"lfo1Rate", 2, 0.01f, 50.0f, 1.0f},
                        {"lfo1Shape", 2, 0.0f, 5.0f, 0.0f},
                        {"lfo1CutoffDepth", 2, -8.0f, 8.0f, 0.0f},
                        {"lfo1ResonanceDepth", 2, -1.0f, 1.0f, 0.0f},
                        {"lfo2Rate", 2, 0.01f, 50.0f, 1.0f},
                        {"lfo2Shape", 2, 0.0f, 5.0f, 0.0f},
                        {"lfo2CutoffDepth", 2, -8.0f, 8.0f, 0.0f},
                        {"lfo2ResonanceDepth", 2, -1.0f, 1.0f, 0.0f}};
    for (int i = 0; i < 11; ++i) {
        const Row& row = rows[i];
        INFO(row.id);
        auto* param = dynamic_cast<juce::RangedAudioParameter*>(params[i]);
        REQUIRE(param != nullptr);
        CHECK(param->getParameterID() == row.id);
        CHECK(param->getVersionHint() == row.hint);
        CHECK(param->getNormalisableRange().start == row.start);
        CHECK(param->getNormalisableRange().end == row.end);
        CHECK(param->convertFrom0to1(param->getDefaultValue()) == Approx(row.defaultValue));
    }

    auto& apvts = p.getValueTreeState();
    auto* cutoff = apvts.getParameter("filterCutoff");
    CHECK(cutoff->convertFrom0to1(0.5f) == Approx(632.456f));
    CHECK(cutoff->convertFrom0to1(1.0f / 3.0f) == Approx(200.0f)); // one decade per third
    CHECK(cutoff->convertTo0to1(2000.0f) == Approx(2.0f / 3.0f));

    auto* resonance = apvts.getParameter("filterResonance");
    CHECK(resonance->getLabel() == "%");
    CHECK(resonance->getText(0.5f, 32) == "50.0");
    CHECK(resonance->getValueForText("25 %") == Approx(0.25f));

    // Frozen order: the choice index is the SvfMode value.
    auto* mode = dynamic_cast<juce::AudioParameterChoice*>(params[2]);
    REQUIRE(mode != nullptr);
    CHECK(mode->choices
          == juce::StringArray{"Low Pass", "High Pass", "Band Pass", "Notch", "Peak", "All Pass"});
    using nisyandan::SvfMode;
    CHECK(mode->choices[static_cast<int>(SvfMode::LowPass)] == "Low Pass");
    CHECK(mode->choices[static_cast<int>(SvfMode::HighPass)] == "High Pass");
    CHECK(mode->choices[static_cast<int>(SvfMode::BandPass)] == "Band Pass");
    CHECK(mode->choices[static_cast<int>(SvfMode::Notch)] == "Notch");
    CHECK(mode->choices[static_cast<int>(SvfMode::Peak)] == "Peak");
    CHECK(mode->choices[static_cast<int>(SvfMode::Allpass)] == "All Pass");

    for (const char* id : {"lfo1Shape", "lfo2Shape"}) {
        INFO(id);
        // Frozen order: the choice index is the LfoShape value.
        auto* shape = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(id));
        REQUIRE(shape != nullptr);
        CHECK(shape->choices
              == juce::StringArray{"Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Sample & Hold"});
        using nisyandan::LfoShape;
        CHECK(shape->choices[static_cast<int>(LfoShape::Sine)] == "Sine");
        CHECK(shape->choices[static_cast<int>(LfoShape::Triangle)] == "Triangle");
        CHECK(shape->choices[static_cast<int>(LfoShape::SawUp)] == "Saw Up");
        CHECK(shape->choices[static_cast<int>(LfoShape::SawDown)] == "Saw Down");
        CHECK(shape->choices[static_cast<int>(LfoShape::Square)] == "Square");
        CHECK(shape->choices[static_cast<int>(LfoShape::SampleAndHold)] == "Sample & Hold");
    }
    for (const char* id : {"lfo1Rate", "lfo2Rate"}) {
        INFO(id);
        auto* rate = apvts.getParameter(id);
        CHECK(rate->getLabel() == "Hz");
        CHECK(rate->convertFrom0to1(0.5f) == Approx(0.7071068f)); // logarithmic: sqrt(0.01 * 50)
        CHECK(rate->getText(rate->convertTo0to1(2.5f), 32) == "2.50");
    }
    for (const char* id : {"lfo1CutoffDepth", "lfo2CutoffDepth"}) {
        INFO(id);
        auto* depth = apvts.getParameter(id);
        CHECK(depth->getLabel() == "oct");
        CHECK(depth->getText(0.5f, 32) == "0.00");
        CHECK(depth->convertFrom0to1(0.5f) == 0.0f); // exactly: a centred depth must not modulate
        CHECK(depth->getValueForText("-2 oct") == Approx(0.375f));
        CHECK(getParam(p, id) == 0.0f);
    }
    for (const char* id : {"lfo1ResonanceDepth", "lfo2ResonanceDepth"}) {
        INFO(id);
        auto* depth = apvts.getParameter(id);
        CHECK(depth->getLabel() == "%");
        CHECK(depth->getText(0.75f, 32) == "50.0");
        CHECK(depth->convertFrom0to1(0.5f) == 0.0f);
        CHECK(depth->getValueForText("-50 %") == Approx(0.25f));
        CHECK(getParam(p, id) == 0.0f);
    }
}

TEST_CASE("A fresh processor carries the current schema version", "[plugin][state]")
{
    NisyandanAudioProcessor p;
    CHECK(np::kStateSchemaVersion == 3);
    CHECK(schemaOf(p) == np::kStateSchemaVersion);
}

TEST_CASE("State round-trips all parameters and the schema version", "[plugin][state]")
{
    NisyandanAudioProcessor a;
    setNonDefaults(a);
    const auto saved = saveState(a);
    const auto xml = parse(saved);
    REQUIRE(xml != nullptr);
    CHECK(xml->hasTagName("NisyandanState"));
    CHECK(xml->getIntAttribute("schemaVersion", -1) == 3);

    NisyandanAudioProcessor b;
    load(b, saved);
    checkValues(b, 2500.0f, 0.5f, 3, kNonDefaultLfos);
    CHECK(schemaOf(b) == 3);
    CHECK(saveState(b) == saved); // saving the restored processor reproduces the blob
}

TEST_CASE("An older schema version loads and is migrated to the current one", "[plugin][state]")
{
    NisyandanAudioProcessor b;
    load(b, stateBlob(0, {}));
    CHECK(schemaOf(b) == np::kStateSchemaVersion);
}

TEST_CASE("A newer schema version loads best-effort and keeps its number", "[plugin][state]")
{
    NisyandanAudioProcessor b;
    load(b, stateBlob(5, {{"filterCutoff", "2500"}, {"filterMode", "3"}, {"fromTheFuture", "1"}}));
    checkValues(b, 2500.0f, 0.0886f, 3);
    CHECK(schemaOf(b) == 5);

    // Saving again must not claim the state conforms to the current schema.
    const auto xml = parse(saveState(b));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", -1) == 5);
}

TEST_CASE("A v2 state sets the LFO parameters to their defaults and is stamped current", "[plugin][state]")
{
    NisyandanAudioProcessor p;
    setNonDefaults(p);
    load(p, stateBlob(2, {{"filterCutoff", "2500"}, {"filterResonance", "0.5"}, {"filterMode", "3"}}));
    checkValues(p, 2500.0f, 0.5f, 3);
    CHECK(schemaOf(p) == 3);
}

TEST_CASE("The v1 golden state loads with default parameters", "[plugin][state][golden]")
{
    NisyandanAudioProcessor p;
    setNonDefaults(p);
    load(p, golden(1));
    checkValues(p, 1000.0f, 0.0886f, 0);
    const auto xml = parse(saveState(p));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", -1) == 3);
}

TEST_CASE("The v2 golden state restores its recorded values", "[plugin][state][golden]")
{
    NisyandanAudioProcessor p;
    setNonDefaults(p);
    load(p, golden(2));
    checkValues(p, 2500.0f, 0.5f, 3); // the LFO parameters are at their defaults
    const auto xml = parse(saveState(p));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", -1) == 3);
}

TEST_CASE("The v3 golden state restores its recorded values", "[plugin][state][golden]")
{
    NisyandanAudioProcessor p;
    load(p, golden(3));
    checkValues(p, 2500.0f, 0.5f, 3, kNonDefaultLfos);
    CHECK(schemaOf(p) == 3);
}

TEST_CASE("Rejected state leaves the current values unchanged", "[plugin][state]")
{
    NisyandanAudioProcessor p;
    setNonDefaults(p);

    p.setStateInformation(nullptr, 0);
    p.setStateInformation(nullptr, 16);
    const char byte = 'x';
    p.setStateInformation(&byte, 0);
    p.setStateInformation(&byte, -5);

    unsigned char garbage[64];
    for (std::size_t i = 0; i < sizeof(garbage); ++i) garbage[i] = static_cast<unsigned char>(i * 37u + 11u);
    p.setStateInformation(garbage, static_cast<int>(sizeof(garbage)));

    const auto valid = stateBlob(2, {{"filterCutoff", "100"}});
    p.setStateInformation(valid.getData(), static_cast<int>(valid.getSize() / 2)); // truncated

    juce::XmlElement foreign("SomeOtherPlugin");
    foreign.setAttribute("schemaVersion", 7);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(foreign, blob);
    load(p, blob);

    const juce::String text = "<NisyandanState/>"; // right tag but not the binary-wrapped format
    p.setStateInformation(text.toRawUTF8(), static_cast<int>(text.getNumBytesAsUTF8()));

    checkValues(p, 2500.0f, 0.5f, 3, kNonDefaultLfos);
    CHECK(schemaOf(p) == np::kStateSchemaVersion);
}

TEST_CASE("Invalid parameter values resolve to finite in-range values", "[plugin][state]")
{
    const auto check = [](const char* cutoff, float expectedCutoff) {
        INFO("cutoff " << cutoff);
        NisyandanAudioProcessor p;
        prepare(p, 48000.0, 512);
        setNonDefaults(p);
        load(p, stateBlob(2, {{"filterCutoff", cutoff}, {"filterResonance", "-5"}, {"filterMode", "99"}}));
        checkValues(p, expectedCutoff, 0.0f, 5);
        for (const float x : render(p, 1024, 512).left) REQUIRE(std::isfinite(x));
    };
    check("nan", 1000.0f); // non-finite: the default applies
    check("inf", 1000.0f);
    check("1e9", 20000.0f);
    check("-3", 20.0f);
}

// Explicit golden regeneration, hidden from ctest. Never overwrites: delete the old blob on purpose first.
//   NISYANDAN_GOLDEN_DIR=<dir> NisyandanPluginTests "[golden-write]"
TEST_CASE("Write the golden state of the current schema", "[.golden-write]")
{
    const auto dir = juce::SystemStats::getEnvironmentVariable("NISYANDAN_GOLDEN_DIR", {});
    if (dir.isEmpty()) SKIP("NISYANDAN_GOLDEN_DIR is not set");

    NisyandanAudioProcessor p;
    const auto file = juce::File(dir).getChildFile("state_v" + juce::String(np::kStateSchemaVersion) + ".bin");
    REQUIRE_FALSE(file.existsAsFile());
    setNonDefaults(p); // the values the golden tests expect
    const auto blob = saveState(p);
    REQUIRE(file.replaceWithData(blob.getData(), blob.getSize()));
}
