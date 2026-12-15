#include "art/api_level.h"
#include "art/runtime.h"
#include "art/system_properties.h"

#include <array>
#include <cstring>

int main() {
    if (!art::set_platform_api_level(1)) return 1;
    if (android_get_device_api_level() != 1) return 2;

    if (!art::property_set_platform_value("ro.build.version.sdk", "1")) return 3;
    std::array<char, 16> property{};
    if (art::property_get("ro.build.version.sdk", property.data(), property.size()) != 1) return 4;
    if (std::strcmp(property.data(), "1") != 0) return 5;

    art::Runtime runtime;
    art::RuntimeOptions options{};
    options.api_level = 1;
    if (runtime.initialize(options) != art::Status::Ok) return 6;
    if (!runtime.is_initialized() || runtime.api_level() != 1) return 7;
    if (runtime.shutdown() != art::Status::Ok) return 8;

    return 0;
}
