#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

#include <nisyandan/Identity.h>

#include <string>

// The core's Identity.h and the juce_add_plugin() call in Source/plugin/CMakeLists.txt must agree.
TEST_CASE("Plugin identity macros match the core Identity constants", "[plugin][identity]")
{
    CHECK(std::string(JucePlugin_Name) == std::string(nisyandan::kProductName));
    CHECK(std::string(JucePlugin_Manufacturer) == std::string(nisyandan::kCompanyName));
    CHECK(std::string(JucePlugin_VersionString) == std::string(nisyandan::kVersion));
    CHECK(static_cast<std::uint32_t>(JucePlugin_ManufacturerCode) == nisyandan::fourCc(nisyandan::kManufacturerCode));
    // Explicit, never random: JUCE would otherwise generate a different PLUGIN_CODE per configure.
    CHECK(static_cast<std::uint32_t>(JucePlugin_PluginCode) == nisyandan::fourCc(nisyandan::kPluginCode));
    CHECK(static_cast<std::uint32_t>(JucePlugin_PluginCode) == 0x4e737964u);
}

TEST_CASE("Plugin is an effect without MIDI", "[plugin][identity]")
{
    NisyandanAudioProcessor p;
    CHECK(p.getName() == juce::String("Nisyandan"));
    CHECK_FALSE(p.acceptsMidi());
    CHECK_FALSE(p.producesMidi());
    CHECK_FALSE(JucePlugin_IsSynth);
    CHECK_FALSE(JucePlugin_WantsMidiInput);
    CHECK_FALSE(JucePlugin_ProducesMidiOutput);
    CHECK(p.getNumPrograms() >= 1);
    CHECK(p.getProgramName(0).isNotEmpty()); // the VST3 validator rejects an empty program name
}
