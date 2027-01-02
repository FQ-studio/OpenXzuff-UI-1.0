#pragma once

#include "../ir/cfg.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace volt::backend::rv64 {

struct CfgRelocation {
    std::size_t instructionIndex = 0;
    std::string target;
};

struct CfgCodegenResult {
    std::vector<std::uint32_t> instructions;
    std::vector<std::string> diagnostics;
    std::uint32_t stackFrameBytes = 0;
    std::vector<CfgRelocation> relocations;

    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

// Emits RV64IM machine words for the verified integer CFG subset.
// Values are kept in stack slots; branch edges perform SSA phi parallel copies.
[[nodiscard]] CfgCodegenResult emitCfg(const ir::cfg::Function& function);
[[nodiscard]] CfgCodegenResult emitModule(const ir::cfg::Module& module);

} // namespace volt::backend::rv64
