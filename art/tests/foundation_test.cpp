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

    art::dex::Header empty_header{};
    const std::array<std::uint8_t, 0> empty_bytes{};
    art::dex::DexFile empty_dex(empty_bytes,empty_header);
    if (runtime.execute_dex_method(empty_dex,0,0).error !=
        art::dex::PipelineError::RuntimeNotReady) return 9;
    options.enable_dex_execution = true;
    if (runtime.initialize(options) != art::Status::Ok) return 10;
    if (!runtime.dex_execution_enabled()) return 11;
    if (runtime.execute_dex_method(empty_dex,0,0).error !=
        art::dex::PipelineError::InvalidMethod) return 12;
    if (runtime.shutdown() != art::Status::Ok) return 13;
    return 0;
}
