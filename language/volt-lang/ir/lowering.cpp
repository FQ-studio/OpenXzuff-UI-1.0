#include "lowering.hpp"

#include "builder.hpp"
#include "../frontend/ast_validation.hpp"
#include "../sema/basic_semantic.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>

namespace volt::ir {
namespace {

using frontend::AstKind;
using frontend::AstNode;

constexpr Type kIntegerType = Type::I32;

std::int64_t parseInteger(const AstNode& node) {
    if (node.value.empty()) throw std::invalid_argument("VLOWER001: empty integer literal");
    std::int64_t value = 0;
    const char* begin = node.value.data();
    const char* end = begin + node.value.size();
    const auto parsed = std::from_chars(begin, end, value, 10);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        throw std::invalid_argument("VLOWER002: malformed or out-of-range integer literal");
    if (value < 0 || value > std::numeric_limits<std::int32_t>::max())
        throw std::out_of_range("VLOWER003: integer literal is outside the supported i32 range");
    return value;
}

ValueId lowerExpression(const AstNode& node, FunctionBuilder& builder) {
    if (node.kind == AstKind::LiteralExpr)
        return builder.constant(kIntegerType, parseInteger(node));

    if (node.kind == AstKind::UnaryExpr) {
        if (node.children.size() != 1)
            throw std::invalid_argument("VLOWER004: unary expression must have exactly one operand");
        const ValueId operand = lowerExpression(*node.children.front(), builder);
        if (node.value == "+") return operand;
        if (node.value == "-") return builder.negate(kIntegerType, operand);
        throw std::invalid_argument("VLOWER005: unsupported unary operator '" + node.value + "'");
    }

    if (node.kind == AstKind::BinaryExpr) {
        if (node.children.size() != 2)
            throw std::invalid_argument("VLOWER006: binary expression must have exactly two operands");
        const ValueId lhs = lowerExpression(*node.children[0], builder);
        const ValueId rhs = lowerExpression(*node.children[1], builder);
        Op op = Op::Return;
        if (node.value == "+") op = Op::Add;
        else if (node.value == "-") op = Op::Subtract;
        else if (node.value == "*") op = Op::Multiply;
        else if (node.value == "/") op = Op::Divide;
        else throw std::invalid_argument("VLOWER007: unsupported binary operator '" + node.value + "'");
        return builder.binary(op, kIntegerType, lhs, rhs);
    }

    throw std::invalid_argument("VLOWER008: unsupported expression AST node '" +
                                std::string(frontend::astKindName(node.kind)) + "'");
}

} // namespace

Function lowerAst(const frontend::AstProgram& program, std::string functionName) {
    const auto validation = frontend::validateAst(program);
    if (!validation.valid()) {
        const auto& diagnostic = validation.diagnostics.front();
        throw std::invalid_argument(diagnostic.code + ": " + diagnostic.message);
    }
    if (functionName.empty())
        throw std::invalid_argument("VLOWER009: IR function name cannot be empty");

    const AstNode& root = *program.root;
    if (root.children.size() != 1 || root.children.front()->kind != AstKind::MainDecl)
        throw std::invalid_argument("VLOWER010: source must contain exactly one @main declaration");

    const AstNode& main = *root.children.front();
    if (main.children.size() != 1 || main.children.front()->kind != AstKind::BlockStmt)
        throw std::invalid_argument("VLOWER011: @main must contain exactly one block");

    const AstNode& block = *main.children.front();
    if (block.children.size() != 1 || block.children.front()->kind != AstKind::ReturnStmt)
        throw std::invalid_argument("VLOWER012: current lowering requires one terminal return statement");

    const AstNode& ret = *block.children.front();
    if (!ret.children.empty()) {
        sema::BasicSemanticAnalyzer analyzer;
        const auto semantic = analyzer.analyze(program);
        if (!semantic.valid()) {
            const auto& diagnostic = semantic.diagnostics.front();
            throw std::invalid_argument(diagnostic.code + ": " + diagnostic.message);
        }
    }
    FunctionBuilder builder(std::move(functionName));
    if (ret.children.empty()) {
        builder.returnVoid();
    } else {
        if (ret.children.size() != 1)
            throw std::invalid_argument("VLOWER013: return statement must have zero or one expression");
        const ValueId result = lowerExpression(*ret.children.front(), builder);
        builder.returnValue(kIntegerType, result);
    }
    return builder.finish();
}

} // namespace volt::ir
