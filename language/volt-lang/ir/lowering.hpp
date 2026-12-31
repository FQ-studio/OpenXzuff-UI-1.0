#pragma once

#include "ir.hpp"
#include "../frontend/ast.hpp"

#include <string>

namespace volt::ir {

// Lowers the currently supported expression-shaped shared AST into verified IR.
// Accepted entry shape: Program -> MainDecl -> BlockStmt -> ReturnStmt -> expression.
// Expressions: integer literals, unary +/- and binary +, -, *, /.
[[nodiscard]] Function lowerAst(const frontend::AstProgram& program,
                                std::string functionName = "main");

} // namespace volt::ir
