#pragma once
#include <cstdint>
#include <string_view>

namespace nisyandan {

// Plugin identity, mirrored from Source/plugin/CMakeLists.txt (juce_add_plugin) and checked against the
// JucePlugin_* macros by the plugin-layer tests. The product name, manufacturer code, plugin code and
// bundle id are FROZEN once a build is released: hosts key saved projects, presets and automation on
// them. Never change those after release. kVersion is not frozen; it tracks each release.
inline constexpr std::string_view kProductName = "Nisyandan";
inline constexpr std::string_view kCompanyName = "Alter";
inline constexpr std::string_view kManufacturerCode = "Altr";
inline constexpr std::string_view kPluginCode = "Nsyd";
inline constexpr std::string_view kBundleId = "com.alter.nisyandan";
// Keep in sync with project(Nisyandan VERSION ...) in the root CMakeLists.txt.
inline constexpr std::string_view kVersion = "0.1.0";

// Packs a four-character code big-endian, the same value JUCE derives for JucePlugin_PluginCode and
// JucePlugin_ManufacturerCode. Returns 0 if the string is not exactly four characters.
constexpr std::uint32_t fourCc(std::string_view code) noexcept
{
    if (code.size() != 4) return 0;
    std::uint32_t v = 0;
    for (const char c : code) v = (v << 8) | static_cast<std::uint8_t>(c);
    return v;
}

} // namespace nisyandan
