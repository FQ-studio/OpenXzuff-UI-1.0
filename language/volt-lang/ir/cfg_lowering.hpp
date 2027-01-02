#pragma once

#include "cfg.hpp"
#include "../frontend/ast.hpp"

#include <string>
#include <vector>

namespace volt::ir::cfg {

// Lowers the checked Volt Basic @main AST into verified SSA control-flow IR.
// Supports i32/bool locals, arithmetic, scalar comparisons, short-circuit
// and/or/not branch conditions, if/else, while, break, continue and i32 returns.
[[nodiscard]] Function lowerAstToCfg(const frontend::AstProgram& program,
                                     std::string functionName = "main");
[[nodiscard]] std::vector<Function> lowerAstModuleToCfg(const frontend::AstProgram& program,
                                                        std::string entryName = "main");

} // namespace volt::ir::cfg
