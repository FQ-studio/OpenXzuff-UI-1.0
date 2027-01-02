#pragma once

#include "../ir/cfg.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace volt::backend::rv64 {

struct CallRelocation { std::size_t instruction = 0; std::string symbol; };

struct CfgCodegenResult {
    std::vector<std::uint32_t> instructions;
    std::vector<std::string> diagnostics;
    std::vector<CallRelocation> callRelocations;
    std::uint32_t stackFrameBytes = 0;

    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

// Emits RV64IM machine words for the verified integer CFG subset.
// Values are kept in stack slots; branch edges perform SSA phi parallel copies.
[[nodiscard]] CfgCodegenResult emitCfg(const ir::cfg::Function& function, bool returnsToCaller = false);
[[nodiscard]] CfgCodegenResult emitModule(const std::vector<ir::cfg::Function>& functions,
                                          const std::string& entryName = "main");

} // namespace volt::backend::rv64
