#pragma once

#include <cstdint>
#include "art/status.h"

namespace art {

struct RuntimeOptions {
    std::uint32_t api_level{0};
    bool enable_jni{false};
    bool enable_dex_execution{false};
};

class Runtime final {
public:
    Runtime() = default;
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    Status initialize(const RuntimeOptions& options) noexcept;
    Status shutdown() noexcept;

    [[nodiscard]] bool is_initialized() const noexcept { return initialized_; }
    [[nodiscard]] std::uint32_t api_level() const noexcept { return api_level_; }

private:
    bool initialized_{false};
    std::uint32_t api_level_{0};
};

} // namespace art
