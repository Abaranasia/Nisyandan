#include <nisyandan/Identity.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cctype>
#include <string_view>

using namespace nisyandan;

namespace {
int countUpper(std::string_view s)
{
    return static_cast<int>(std::count_if(s.begin(), s.end(), [](char c) { return std::isupper(static_cast<unsigned char>(c)) != 0; }));
}
} // namespace

// The identity values are a frozen public contract (hosts key saved projects on them), so they are
// written out literally here on purpose and not derived from the code under test.
TEST_CASE("Identity constants match the frozen plugin identity", "[identity]")
{
    CHECK(kProductName == "Nisyandan");
    CHECK(kCompanyName == "Alter");
    CHECK(kManufacturerCode == "Altr");
    CHECK(kPluginCode == "Nsyd");
    CHECK(kBundleId == "com.alter.nisyandan");
}

// Not frozen: bump together with project(... VERSION ...) in the root CMakeLists.txt at each release.
TEST_CASE("Version constant matches the current release", "[identity]")
{
    CHECK(kVersion == "0.1.0");
}

TEST_CASE("Plugin and manufacturer codes are explicit, four characters and AU-valid", "[identity]")
{
    CHECK(kPluginCode.size() == 4);
    CHECK(kManufacturerCode.size() == 4);
    CHECK(countUpper(kPluginCode) == 1);       // AU needs exactly one uppercase char in the plugin code
    CHECK(countUpper(kManufacturerCode) >= 1); // and at least one in the manufacturer code
    CHECK(kPluginCode != kManufacturerCode);
}

TEST_CASE("fourCc packs characters big-endian like a multi-character literal", "[identity]")
{
    static_assert(fourCc("Nsyd") == 0x4e737964u, "N s y d");
    CHECK(fourCc("Nsyd") == 0x4e737964u);
    CHECK(fourCc("Altr") == 0x416c7472u);
    CHECK(fourCc("abcd") == 0x61626364u);
}

TEST_CASE("Bundle id follows the company domain style and names the product", "[identity]")
{
    CHECK(kBundleId.rfind("com.alter.", 0) == 0);
    std::string lowerProduct(kProductName);
    std::transform(lowerProduct.begin(), lowerProduct.end(), lowerProduct.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    CHECK(kBundleId.substr(kBundleId.rfind('.') + 1) == lowerProduct);
}
