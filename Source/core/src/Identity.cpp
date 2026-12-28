#include <nisyandan/Identity.h>

namespace nisyandan {

// Compile-time guards for the frozen identity: a four-character code with a single uppercase letter
// (the AU rule) can never be left empty or random.
static_assert(fourCc(kPluginCode) == 0x4e737964u, "PLUGIN_CODE must stay 'Nsyd'");
static_assert(fourCc(kManufacturerCode) == 0x416c7472u, "MANUFACTURER_CODE must stay 'Altr'");

} // namespace nisyandan
