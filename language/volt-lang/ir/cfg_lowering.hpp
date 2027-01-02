#pragma once

#include "cfg.hpp"
#include "../frontend/ast.hpp"
#include "../module/module_resolver.hpp"

#include <string>
#include <vector>

namespace volt::ir::cfg {

// Lowers checked Volt Basic entry and function bodies into verified SSA CFGs.
// Direct calls use the RV64 integer ABI (up to eight i32 arguments and i32 results).
// Function bodies support the checked local, arithmetic and control-flow subset.
[[nodiscard]] Function lowerAstToCfg(const frontend::AstProgram& program,
                                     std::string functionName = "main");
[[nodiscard]] std::vector<Function> lowerAstModuleToCfg(const frontend::AstProgram& program,
                                                        std::string entryName = "main",
                                                        const module::Resolution* resolution = nullptr);

} // namespace volt::ir::cfg
