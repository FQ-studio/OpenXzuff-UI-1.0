#pragma once

#include <cstdint>

namespace art {

bool set_platform_api_level(std::uint32_t api_level) noexcept;
std::uint32_t get_platform_api_level() noexcept;

} // namespace art

extern "C" int android_get_device_api_level() noexcept;
