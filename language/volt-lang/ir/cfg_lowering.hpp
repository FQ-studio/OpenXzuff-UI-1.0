#pragma once

#include "cfg.hpp"
#include "../frontend/ast.hpp"

#include <string>

namespace volt::ir::cfg {

// Lowers the checked Volt Basic @main AST into verified SSA control-flow IR.
// Supports i32 locals, arithmetic, == and < conditions, if/else, while,
// break, continue and integer returns.
[[nodiscard]] Function lowerAstToCfg(const frontend::AstProgram& program,
                                     std::string functionName = "main");

} // namespace volt::ir::cfg
