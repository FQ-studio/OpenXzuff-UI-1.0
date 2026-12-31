#include "cfg_lowering.hpp"

#include "../frontend/ast_validation.hpp"
#include "../sema/basic_semantic.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace volt::ir::cfg {
namespace {
using frontend::AstKind;
using frontend::AstNode;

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

ValueId lowerCondition(const AstNode& node, Builder& builder) {
    if (node.kind == AstKind::LiteralExpr &&
        (node.value == "true" || node.value == "false"))
        return builder.constant(Type::I1, node.value == "true" ? 1 : 0);

    if (node.kind != AstKind::BinaryExpr || node.children.size() != 2 ||
        (node.value != "<" && node.value != "=="))
        throw std::invalid_argument("VCFGLOW002: condition supports bool literals and i32 '<' or '==' comparisons");

    const ValueId lhs = builder.constant(Type::I32, integerLiteral(*node.children[0]));
    const ValueId rhs = builder.constant(Type::I32, integerLiteral(*node.children[1]));
    return builder.compare(node.value == "<" ? Op::CompareLess : Op::CompareEqual, lhs, rhs);
}

void lowerReturnArm(const AstNode& block, Builder& builder) {
    if (block.kind != AstKind::BlockStmt || block.children.size() != 1 ||
        block.children.front()->kind != AstKind::ReturnStmt ||
        block.children.front()->children.size() != 1)
        throw std::invalid_argument("VCFGLOW003: each if/else arm must contain exactly one i32 return");
    const auto& expression = *block.children.front()->children.front();
    const ValueId value = builder.constant(Type::I32, integerLiteral(expression));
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
