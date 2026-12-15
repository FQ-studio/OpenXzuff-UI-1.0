#pragma once

#include <cstddef>

namespace art {

// Returns the property's value length, or 0 when the property is not present.
// The output is always NUL-terminated when value is non-null and value_size > 0.
int property_get(const char* key, char* value, std::size_t value_size) noexcept;

// Platform integration point. The platform supplies immutable properties
// (for example, ro.build.version.sdk) during early runtime initialization.
bool property_set_platform_value(const char* key, const char* value) noexcept;

} // namespace art

extern "C" int __system_property_get(const char* name, char* value) noexcept;
