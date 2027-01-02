#include "lowering.hpp"

#include <algorithm>

#include "builder.hpp"
#include "../frontend/ast_validation.hpp"
#include "../sema/basic_semantic.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>

namespace volt::ir {
namespace {

using frontend::AstKind;
using frontend::AstNode;
using ValueEnvironment = std::unordered_map<std::string, ValueId>;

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

ValueId lowerExpression(const AstNode& node, FunctionBuilder& builder,
                        const ValueEnvironment& values) {
    if (node.kind == AstKind::LiteralExpr)
        return builder.constant(kIntegerType, parseInteger(node));

    if (node.kind == AstKind::IdentifierExpr) {
        const auto found = values.find(node.value);
        if (found == values.end())
            throw std::invalid_argument("VLOWER014: identifier has no lowered local value: '" + node.value + "'");
        return found->second;
    }

    if (node.kind == AstKind::UnaryExpr) {
        if (node.children.size() != 1)
            throw std::invalid_argument("VLOWER004: unary expression must have exactly one operand");
        const ValueId operand = lowerExpression(*node.children.front(), builder, values);
        if (node.value == "+") return operand;
        if (node.value == "-") return builder.negate(kIntegerType, operand);
        throw std::invalid_argument("VLOWER005: unsupported unary operator '" + node.value + "'");
    }

    if (node.kind == AstKind::BinaryExpr) {
        if (node.children.size() != 2)
            throw std::invalid_argument("VLOWER006: binary expression must have exactly two operands");
        const ValueId lhs = lowerExpression(*node.children[0], builder, values);
        const ValueId rhs = lowerExpression(*node.children[1], builder, values);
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

bool isI32Declaration(const AstNode& declaration) {
    for (const auto& child : declaration.children) {
        if (child->kind == AstKind::TypeExpr) return child->value == "i32";
    }
    return true;
}

void lowerDeclaration(const AstNode& declaration, FunctionBuilder& builder,
                      ValueEnvironment& values) {
    if (values.find(declaration.value) != values.end())
        throw std::invalid_argument("VLOWER015: duplicate local declaration '" + declaration.value + "'");
    if (!isI32Declaration(declaration))
        throw std::invalid_argument("VLOWER016: current IR lowering supports i32 locals only");
    const AstNode* initializer = nullptr;
    for (const auto& child : declaration.children)
        if (child->kind != AstKind::TypeExpr) initializer = child.get();
    if (initializer == nullptr)
        throw std::invalid_argument("VLOWER017: local declaration requires an initializer for IR lowering");
    values.emplace(declaration.value, lowerExpression(*initializer, builder, values));
}

void lowerBlock(const AstNode& block, FunctionBuilder& builder, ValueEnvironment& values,
                bool requireReturn) {
    for (std::size_t i = 0; i < block.children.size(); ++i) {
        const AstNode& statement = *block.children[i];
        if (statement.kind == AstKind::BlockStmt) {
            ValueEnvironment nested = values;
            lowerBlock(statement, builder, nested, false);
            if (builder.terminated()) return;
            for (auto& [name, value] : values) {
                const auto updated = nested.find(name);
                if (updated != nested.end()) value = updated->second;
            }
            continue;
        }
        if (statement.kind == AstKind::ConstantDecl || statement.kind == AstKind::VariableDecl) {
            lowerDeclaration(statement, builder, values);
            continue;
        }
        if (statement.kind == AstKind::AssignmentStmt) {
            if (statement.children.size() != 2 ||
                statement.children.front()->kind != AstKind::IdentifierExpr)
                throw std::invalid_argument("VLOWER018: only local-name assignments are supported");
            const std::string& name = statement.children.front()->value;
            if (values.find(name) == values.end())
                throw std::invalid_argument("VLOWER019: assignment target has no lowered local value: '" + name + "'");
            values[name] = lowerExpression(*statement.children[1], builder, values);
            continue;
        }
        if (statement.kind == AstKind::ReturnStmt) {
            if (i + 1 != block.children.size())
                throw std::invalid_argument("VLOWER020: return must be the final statement in a lowered block");
            if (statement.children.empty()) builder.returnVoid();
            else {
                if (statement.children.size() != 1)
                    throw std::invalid_argument("VLOWER013: return statement must have zero or one expression");
                const ValueId result = lowerExpression(*statement.children.front(), builder, values);
                builder.returnValue(kIntegerType, result);
            }
            return;
        }
        throw std::invalid_argument("VLOWER021: statement kind '" +
            std::string(frontend::astKindName(statement.kind)) + "' is not yet supported by IR lowering");
    }
    if (requireReturn)
        throw std::invalid_argument("VLOWER022: lowered @main block must end with a return statement");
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

    sema::BasicSemanticAnalyzer analyzer;
    const auto semantic = analyzer.analyze(program);
    if (!semantic.valid()) {
        const auto found = std::find_if(semantic.diagnostics.begin(), semantic.diagnostics.end(),
            [](const sema::Diagnostic& diagnostic) {
                return diagnostic.severity == sema::Diagnostic::Severity::Error;
            });
        if (found != semantic.diagnostics.end())
            throw std::invalid_argument(found->code + ": " + found->message);
        throw std::invalid_argument("VLOWER023: semantic analysis rejected source before IR lowering");
    }

    const AstNode& root = *program.root;
    if (root.children.size() != 1 || root.children.front()->kind != AstKind::MainDecl)
        throw std::invalid_argument("VLOWER010: source must contain exactly one @main declaration");

    const AstNode& main = *root.children.front();
    if (main.children.size() != 1 || main.children.front()->kind != AstKind::BlockStmt)
        throw std::invalid_argument("VLOWER011: @main must contain exactly one block");

    FunctionBuilder builder(std::move(functionName));
    ValueEnvironment values;
    lowerBlock(*main.children.front(), builder, values, true);
    return builder.finish();
}

} // namespace volt::ir
