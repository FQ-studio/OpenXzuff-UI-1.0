#pragma once

#include "cfg.hpp"
#include "../frontend/ast.hpp"

#include <string>

namespace volt::ir::cfg {

// Lowers the currently supported Basic @main if/else form where each arm
// consists of one i32 return. Conditions support bool literals and i32 < / ==.
[[nodiscard]] Function lowerIfElseAst(const frontend::AstProgram& program,
                                      std::string functionName = "main");

} // namespace volt::ir::cfg
