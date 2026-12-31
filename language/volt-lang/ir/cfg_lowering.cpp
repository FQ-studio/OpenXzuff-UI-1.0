#include "cfg_lowering.hpp"

#include "../frontend/ast_validation.hpp"
#include "../sema/basic_semantic.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>

namespace volt::ir::cfg {
namespace {
using frontend::AstKind;
using frontend::AstNode;

constexpr Type kIntegerType = Type::I32;

std::int64_t checkedI32(std::int64_t value) {
    if (value < std::numeric_limits<std::int32_t>::min() ||
        value > std::numeric_limits<std::int32_t>::max())
        throw std::out_of_range("VCFGLOW009: i32 arithmetic overflow");
    return value;
}

std::int64_t integerLiteral(const AstNode& node) {
    std::int64_t value = 0;
    const auto parsed = std::from_chars(node.value.data(),
        node.value.data() + node.value.size(), value, 10);
    if (node.kind != AstKind::LiteralExpr || parsed.ec != std::errc{} ||
        parsed.ptr != node.value.data() + node.value.size() ||
        value < 0 || value > std::numeric_limits<std::int32_t>::max())
        throw std::invalid_argument("VCFGLOW001: expected an in-range non-negative i32 literal");
    return value;
}

// Validate constant-only expressions before emitting CFG instructions. This
// keeps divide-by-zero and signed i32 overflow diagnostics deterministic.
std::int64_t evaluateI32(const AstNode& node) {
    if (node.kind == AstKind::LiteralExpr) return integerLiteral(node);
    if (node.kind == AstKind::UnaryExpr) {
        if (node.children.size() != 1)
            throw std::invalid_argument("VCFGLOW010: unary expression must have exactly one operand");
        const auto value = evaluateI32(*node.children.front());
        if (node.value == "+") return value;
        if (node.value == "-") return checkedI32(-value);
        throw std::invalid_argument("VCFGLOW011: unsupported unary operator '" + node.value + "'");
    }
    if (node.kind == AstKind::BinaryExpr) {
        if (node.children.size() != 2)
            throw std::invalid_argument("VCFGLOW012: binary expression must have exactly two operands");
        const auto lhs = evaluateI32(*node.children[0]);
        const auto rhs = evaluateI32(*node.children[1]);
        if (node.value == "+") return checkedI32(lhs + rhs);
        if (node.value == "-") return checkedI32(lhs - rhs);
        if (node.value == "*") return checkedI32(lhs * rhs);
        if (node.value == "/") {
            if (rhs == 0) throw std::domain_error("VCFGLOW013: division by zero");
            return checkedI32(lhs / rhs);
        }
        throw std::invalid_argument("VCFGLOW014: unsupported binary operator '" + node.value + "'");
    }
    throw std::invalid_argument("VCFGLOW015: unsupported i32 expression AST node '" +
                                std::string(frontend::astKindName(node.kind)) + "'");
}

ValueId lowerI32Expression(const AstNode& node, Builder& builder) {
    if (node.kind == AstKind::LiteralExpr)
        return builder.constant(kIntegerType, integerLiteral(node));
    if (node.kind == AstKind::UnaryExpr) {
        if (node.children.size() != 1)
            throw std::invalid_argument("VCFGLOW010: unary expression must have exactly one operand");
        const ValueId operand = lowerI32Expression(*node.children.front(), builder);
        if (node.value == "+") return operand;
        if (node.value == "-") return builder.negate(kIntegerType, operand);
        throw std::invalid_argument("VCFGLOW011: unsupported unary operator '" + node.value + "'");
    }
    if (node.kind == AstKind::BinaryExpr) {
        if (node.children.size() != 2)
            throw std::invalid_argument("VCFGLOW012: binary expression must have exactly two operands");
        const ValueId lhs = lowerI32Expression(*node.children[0], builder);
        const ValueId rhs = lowerI32Expression(*node.children[1], builder);
        Op op = Op::Add;
        if (node.value == "+") op = Op::Add;
        else if (node.value == "-") op = Op::Subtract;
        else if (node.value == "*") op = Op::Multiply;
        else if (node.value == "/") op = Op::Divide;
        else throw std::invalid_argument("VCFGLOW014: unsupported binary operator '" + node.value + "'");
        return builder.binary(op, kIntegerType, lhs, rhs);
    }
    throw std::invalid_argument("VCFGLOW015: unsupported i32 expression AST node '" +
                                std::string(frontend::astKindName(node.kind)) + "'");
}

ValueId lowerCondition(const AstNode& node, Builder& builder) {
    if (node.kind == AstKind::LiteralExpr &&
        (node.value == "true" || node.value == "false"))
        return builder.constant(Type::I1, node.value == "true" ? 1 : 0);

    if (node.kind != AstKind::BinaryExpr || node.children.size() != 2)
        throw std::invalid_argument("VCFGLOW002: condition supports bool literals and signed i32 comparisons");

    Op comparison = Op::CompareEqual;
    if (node.value == "==") comparison = Op::CompareEqual;
    else if (node.value == "!=") comparison = Op::CompareNotEqual;
    else if (node.value == "<") comparison = Op::CompareLess;
    else if (node.value == "<=") comparison = Op::CompareLessEqual;
    else if (node.value == ">") comparison = Op::CompareGreater;
    else if (node.value == ">=") comparison = Op::CompareGreaterEqual;
    else throw std::invalid_argument("VCFGLOW002: unsupported condition operator '" + node.value + "'");

    (void)evaluateI32(*node.children[0]);
    (void)evaluateI32(*node.children[1]);
    const ValueId lhs = lowerI32Expression(*node.children[0], builder);
    const ValueId rhs = lowerI32Expression(*node.children[1], builder);
    return builder.compare(comparison, lhs, rhs);
}

void lowerReturnArm(const AstNode& block, Builder& builder) {
    if (block.kind != AstKind::BlockStmt || block.children.size() != 1 ||
        block.children.front()->kind != AstKind::ReturnStmt ||
        block.children.front()->children.size() != 1)
        throw std::invalid_argument("VCFGLOW003: each if/else arm must contain exactly one i32 return");
    const auto& expression = *block.children.front()->children.front();
    (void)evaluateI32(expression);
    const ValueId value = lowerI32Expression(expression, builder);
    builder.returnValue(Type::I32, value);
}
} // namespace

Function lowerIfElseAst(const frontend::AstProgram& program, std::string functionName) {
    const auto structural = frontend::validateAst(program);
    if (!structural.valid())
        throw std::invalid_argument(structural.diagnostics.front().code + ": " +
                                    structural.diagnostics.front().message);
    if (functionName.empty())
        throw std::invalid_argument("VCFGLOW004: function name cannot be empty");

    sema::BasicSemanticAnalyzer analyzer;
    const auto semantic = analyzer.analyze(program);
    if (!semantic.valid())
        throw std::invalid_argument(semantic.diagnostics.front().code + ": " +
                                    semantic.diagnostics.front().message);

    if (program.root->children.size() != 1 ||
        program.root->children.front()->kind != AstKind::MainDecl)
        throw std::invalid_argument("VCFGLOW005: source must contain exactly one @main declaration");
    const auto& main = *program.root->children.front();
    if (main.children.size() != 1 || main.children.front()->kind != AstKind::BlockStmt)
        throw std::invalid_argument("VCFGLOW006: @main must contain one block");
    const auto& body = *main.children.front();
    if (body.children.size() != 1 || body.children.front()->kind != AstKind::IfStmt)
        throw std::invalid_argument("VCFGLOW007: @main must contain one if/else statement");
    const auto& branch = *body.children.front();
    if (branch.children.size() != 3)
        throw std::invalid_argument("VCFGLOW008: if/else requires condition, then block and else block");

    Builder builder(std::move(functionName));
    const BlockId entry = builder.createBlock();
    const BlockId thenBlock = builder.createBlock();
    const BlockId elseBlock = builder.createBlock();
    builder.setInsertPoint(entry);
    const ValueId condition = lowerCondition(*branch.children[0], builder);
    builder.conditionalBranch(condition, thenBlock, elseBlock);
    builder.setInsertPoint(thenBlock);
    lowerReturnArm(*branch.children[1], builder);
    builder.setInsertPoint(elseBlock);
    lowerReturnArm(*branch.children[2], builder);
    return builder.finish();
}
} // namespace volt::ir::cfg
