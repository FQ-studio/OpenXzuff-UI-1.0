#include "art/api_level.h"

#include <atomic>
#include <limits>

namespace {
std::atomic<std::uint32_t> platform_api_level{0};
}

namespace art {

bool set_platform_api_level(std::uint32_t api_level) noexcept {
    if (api_level == 0 || api_level > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
        return false;
    }
    platform_api_level.store(api_level, std::memory_order_release);
    return true;
}

std::uint32_t get_platform_api_level() noexcept {
    return platform_api_level.load(std::memory_order_acquire);
}

} // namespace art

extern "C" int android_get_device_api_level() noexcept {
    return static_cast<int>(art::get_platform_api_level());
}
