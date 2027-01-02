#pragma once

#include "cfg.hpp"
#include "../frontend/ast.hpp"

#include <string>

namespace volt::ir::cfg {

// Lowers the checked Volt Basic @main AST into verified SSA control-flow IR.
// Supports i32/bool locals, arithmetic, scalar comparisons, short-circuit
// and/or/not branch conditions, if/else, while, break, continue and i32 returns.
[[nodiscard]] Function lowerAstToCfg(const frontend::AstProgram& program,
                                     std::string functionName = "main");
[[nodiscard]] Module lowerAstToCfgModule(const frontend::AstProgram& program,
                                         std::string entryFunction = "main");

} // namespace volt::ir::cfg
