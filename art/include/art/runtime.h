#pragma once

#include <cstdint>
#include <span>
#include "art/status.h"
#include "art/dex/execution.h"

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
    [[nodiscard]] bool dex_execution_enabled() const noexcept { return dex_enabled_; }
    [[nodiscard]] dex::MethodExecution execute_dex_method(
        const dex::DexFile& file, std::uint32_t class_def_index,
        std::uint32_t method_index,
        std::span<const std::int32_t> arguments = {},
        std::size_t step_limit = 100000) const noexcept;
private:
    bool initialized_{false};
    bool dex_enabled_{false};
    std::uint32_t api_level_{0};
};
} // namespace art
