#pragma once

#include "../ir/cfg.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace volt::backend::rv64 {

struct CfgCodegenResult {
    std::vector<std::uint32_t> instructions;
    std::vector<std::string> diagnostics;
    std::uint32_t stackFrameBytes = 0;

    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

// Emits RV64IM machine words for the verified integer CFG subset.
// Values are kept in stack slots; branch edges perform SSA phi parallel copies.
[[nodiscard]] CfgCodegenResult emitCfg(const ir::cfg::Function& function);

} // namespace volt::backend::rv64
