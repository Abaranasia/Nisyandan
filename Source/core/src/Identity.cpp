#include <nisyandan/Identity.h>

namespace nisyandan {

// Compile-time guards: the core's copy of the two codes cannot silently drift from the intended
// literals. They do NOT check the JUCE side; the plugin tests compare these against JucePlugin_*.
static_assert(fourCc(kPluginCode) == 0x4e737964u, "PLUGIN_CODE must stay 'Nsyd'");
static_assert(fourCc(kManufacturerCode) == 0x416c7472u, "MANUFACTURER_CODE must stay 'Altr'");

} // namespace nisyandan
