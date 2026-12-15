#include "art/system_properties.h"

#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace {
std::mutex properties_mutex;
std::unordered_map<std::string, std::string> platform_properties;
}

namespace art {

int property_get(const char* key, char* value, std::size_t value_size) noexcept {
    if (value != nullptr && value_size > 0) {
        value[0] = '\0';
    }
    if (key == nullptr || value == nullptr || value_size == 0) {
        return 0;
    }

    std::lock_guard<std::mutex> lock(properties_mutex);
    const auto it = platform_properties.find(key);
    if (it == platform_properties.end()) {
        return 0;
    }

    const std::size_t copied = it->second.size() < value_size - 1
        ? it->second.size()
        : value_size - 1;
    std::memcpy(value, it->second.data(), copied);
    value[copied] = '\0';
    return static_cast<int>(copied);
}

bool property_set_platform_value(const char* key, const char* value) noexcept {
    if (key == nullptr || value == nullptr || key[0] == '\0') {
        return false;
    }
    std::lock_guard<std::mutex> lock(properties_mutex);
    platform_properties[ key ] = value;
    return true;
}

} // namespace art

extern "C" int __system_property_get(const char* name, char* value) noexcept {
    // Bionic's public API uses PROP_VALUE_MAX (92) bytes for this legacy call.
    return art::property_get(name, value, 92);
}
