#include <algorithm>
#include <charconv>
#include <array>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../../volt-lang/sema/semantic.hpp"
#include "../../volt-lang/frontend/lexer.hpp"
#include "../../volt-lang/frontend/ast.hpp"
#include "../../volt-lang/frontend/ast_validation.hpp"
#include "../../volt-lang/ir/lowering.hpp"
#include "../../volt-lang/ir/cfg.hpp"
#include "../../volt-lang/ir/cfg_lowering.hpp"
#include "../../volt-lang/ir/optimizer.hpp"
#include "../../volt-lang/plugin/plugin.hpp"
#include "../../volt-lang/plugin/plugin_loader.hpp"
#include "../../volt-lang/frontend/parser.hpp"
#include "../../volt-lang/sema/basic_semantic.hpp"
#include "../../volt-lang/module/module_resolver.hpp"

namespace {

using Token = volt::frontend::Token;
using Lexer = volt::frontend::Lexer;

enum class VoltType { I32 };
enum class AstExprKind { Integer, Negate, Add, Subtract, Multiply, Divide };

struct AstExpression {
    AstExprKind kind = AstExprKind::Integer;
    std::int64_t integer = 0;
    volt::frontend::SourceSpan span{};
    std::unique_ptr<AstExpression> left;
    std::unique_ptr<AstExpression> right;
};

volt::frontend::SourceSpan sourceSpan(const Token& token) {
    volt::frontend::SourceSpan span{};
    span.beginLine = token.line;
    span.endLine = token.line;
    span.beginColumn = token.column;
    span.endColumn = token.column + token.text.size();
    return span;
}

std::unique_ptr<AstExpression> astInteger(std::int64_t value, volt::frontend::SourceSpan span = {}) {
    auto node = std::make_unique<AstExpression>();
    node->kind = AstExprKind::Integer;
    node->integer = value;
    node->span = span;
    return node;
}

std::unique_ptr<AstExpression> astUnary(AstExprKind kind, std::unique_ptr<AstExpression> operand,
                                        volt::frontend::SourceSpan span = {}) {
    auto node = std::make_unique<AstExpression>();
    node->kind = kind;
    node->span = span;
    node->left = std::move(operand);
    return node;
}

std::unique_ptr<AstExpression> astBinary(AstExprKind kind, std::unique_ptr<AstExpression> left,
                                         std::unique_ptr<AstExpression> right,
                                         volt::frontend::SourceSpan span = {}) {
    auto node = std::make_unique<AstExpression>();
    node->kind = kind;
    node->span = span;
    node->left = std::move(left);
    node->right = std::move(right);
    return node;
}

struct ParserDiagnostic : std::runtime_error {
    std::string code;
    std::size_t line;
    std::size_t column;

    ParserDiagnostic(std::string diagnosticCode, std::string message,
                     std::size_t sourceLine, std::size_t sourceColumn)
        : std::runtime_error(std::move(message)), code(std::move(diagnosticCode)),
          line(sourceLine), column(sourceColumn) {}
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    std::unique_ptr<AstExpression> parseMainReturn() {
        if (current().text == "@" && lookahead(1).text == "address_alias") parseAddressAliases();
        expect("@");
        expect("main");
        if (current().text == "<end>") return astInteger(0);
        expect("{");
        if (current().text == "}") {
            expect("}");
            if (current().text != "<end>") fail("only one @main entry point is supported");
            return astInteger(0);
        }
        expect("return");
        auto parsed = parseAdditive();
        expect(";");
        expect("}");
        if (current().text != "<end>") fail("only one @main entry point is supported");
        return parsed;
    }

private:
    const Token& lookahead(std::size_t offset) const {
        const std::size_t target = index_ + offset;
        return tokens_.at(target < tokens_.size() ? target : tokens_.size() - 1);
    }

    void parseAddressAliases() {
        expect("@");
        expect("address_alias");
        expect("{");
        std::unordered_map<std::string, std::string> declarations;
        while (current().text != "}") {
            if (current().text == "<end>") fail("unterminated @address_alias block");
            std::string name = current().text;
            if (name == "<quoted>") fail("invalid alias name");
            ++index_;
            if (name.rfind("<quoted>", 0) == 0) name.erase(0, 8);
            if (name.empty() || name.front() == '<') fail("expected alias name");
            expect("=");
            std::string target = current().text;
            if (target == "<end>" || target == "{" || target == "}") fail("expected address literal or alias name");
            if (target.rfind("<quoted>", 0) == 0) target.erase(0, 8);
            ++index_;
            expect(";");
            if (!declarations.emplace(name, target).second) fail("duplicate alias name '" + name + "'");
        }
        expect("}");

        std::unordered_map<std::string, std::uint64_t> resolved;
        std::unordered_map<std::string, int> state;
        std::function<std::uint64_t(const std::string&)> resolve = [&](const std::string& name) -> std::uint64_t {
            if (const auto found = resolved.find(name); found != resolved.end()) return found->second;
            if (state[name] == 1) fail("circular alias involving '" + name + "'");
            const auto entry = declarations.find(name);
            if (entry == declarations.end()) fail("unknown alias '" + name + "'");
            state[name] = 1;
            const std::string& value = entry->second;
            std::uint64_t address = 0;
            if (value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
                try {
                    std::size_t consumed = 0;
                    address = std::stoull(value, &consumed, 16);
                    if (consumed != value.size()) fail("invalid hexadecimal address '" + value + "'");
                } catch (const std::exception&) {
                    fail("hexadecimal address is outside the RV64 unsigned range");
                }
            } else {
                address = resolve(value);
            }
            state[name] = 2;
            resolved.emplace(name, address);
            return address;
        };
        for (const auto& item : declarations) (void)resolve(item.first);
    }

    static constexpr std::int64_t I32_MAX = 2147483647LL;

    std::unique_ptr<AstExpression> parseAdditive() {
        auto value = parseMultiplicative();
        while (current().text == "+" || current().text == "-") {
            const Token operation = current();
            const bool add = operation.text == "+";
            ++index_;
            auto rhs = parseMultiplicative();
            value = astBinary(add ? AstExprKind::Add : AstExprKind::Subtract, std::move(value), std::move(rhs), sourceSpan(operation));
        }
        return value;
    }

    std::unique_ptr<AstExpression> parseMultiplicative() {
        auto value = parseUnary();
        while (current().text == "*" || current().text == "/") {
            const Token operation = current();
            const bool multiply = operation.text == "*";
            ++index_;
            auto rhs = parseUnary();
            value = astBinary(multiply ? AstExprKind::Multiply : AstExprKind::Divide, std::move(value), std::move(rhs), sourceSpan(operation));
        }
        return value;
    }

    std::unique_ptr<AstExpression> parseUnary() {
        if (current().text == "+" || current().text == "-") {
            const Token operation = current();
            const bool negative = operation.text == "-";
            ++index_;
            auto operand = parseUnary();
            return negative ? astUnary(AstExprKind::Negate, std::move(operand), sourceSpan(operation)) : std::move(operand);
        }
        return parsePrimary();
    }

    std::unique_ptr<AstExpression> parsePrimary() {
        if (current().text == "(") {
            expect("(");
            auto value = parseAdditive();
            expect(")");
            return value;
        }
        const Token token = current();
        std::int64_t value = 0;
        try {
            std::size_t consumed = 0;
            value = std::stoll(token.text, &consumed, 10);
            if (consumed != token.text.size()) fail("expected an integer expression");
        } catch (const std::exception&) {
            fail("expected an integer expression");
        }
        ++index_;
        if (value < 0 || value > I32_MAX) fail("integer literal is outside the signed i32 range");
        return astInteger(value, sourceSpan(token));
    }

    const Token& current() const { return tokens_.at(index_); }
    [[noreturn]] void fail(const std::string& message) const {
        const Token& token = current();
        throw ParserDiagnostic("VPARSE001", message, token.line, token.column);
    }
    void expect(const std::string& expected) {
        if (current().text != expected) fail("expected '" + expected + "', found '" + current().text + "'");
        ++index_;
    }
    std::vector<Token> tokens_;
    std::size_t index_ = 0;
};


// Typed, ordered IR for the supported constant-expression subset.
// Each instruction's result is its index in the vector (SSA-like values).
struct AstMainFunction {
    VoltType returnType = VoltType::I32;
    std::unique_ptr<AstExpression> returnExpression;
};

struct VoltAstModule {
    AstMainFunction main;
    volt::frontend::AstProgram frontendAst;
};

std::unique_ptr<volt::frontend::AstNode> lowerExpressionToSharedAst(const AstExpression& expression) {
    using volt::frontend::AstKind;
    std::string value;
    AstKind kind = AstKind::LiteralExpr;
    switch (expression.kind) {
    case AstExprKind::Integer:
        value = std::to_string(expression.integer);
        break;
    case AstExprKind::Negate:
        kind = AstKind::UnaryExpr;
        value = "-";
        break;
    case AstExprKind::Add:
        kind = AstKind::BinaryExpr;
        value = "+";
        break;
    case AstExprKind::Subtract:
        kind = AstKind::BinaryExpr;
        value = "-";
        break;
    case AstExprKind::Multiply:
        kind = AstKind::BinaryExpr;
        value = "*";
        break;
    case AstExprKind::Divide:
        kind = AstKind::BinaryExpr;
        value = "/";
        break;
    }
    auto node = std::make_unique<volt::frontend::AstNode>(kind, expression.span, value);
    if (expression.left) node->append(lowerExpressionToSharedAst(*expression.left));
    if (expression.right) node->append(lowerExpressionToSharedAst(*expression.right));
    return node;
}

enum class IrOpcode { ConstantI32, NegateI32, AddI32, SubtractI32, MultiplyI32, DivideI32 };

struct IrInstruction {
    IrOpcode opcode = IrOpcode::ConstantI32;
    VoltType type = VoltType::I32;
    std::uint32_t lhs = 0;
    std::uint32_t rhs = 0;
    std::int32_t immediate = 0;
};

struct VoltIrModule {
    std::vector<IrInstruction> instructions;
    std::uint32_t returnValue = 0;
    std::int32_t foldedReturn = 0;
};

VoltAstModule buildAstForSupportedMain(std::unique_ptr<AstExpression> expression) {
    VoltAstModule module{AstMainFunction{VoltType::I32, std::move(expression)}, {}};
    auto& program = module.frontendAst.createRoot();
    auto main = std::make_unique<volt::frontend::AstNode>(volt::frontend::AstKind::MainDecl);
    auto block = std::make_unique<volt::frontend::AstNode>(volt::frontend::AstKind::BlockStmt);
    auto result = std::make_unique<volt::frontend::AstNode>(volt::frontend::AstKind::ReturnStmt);
    if (module.main.returnExpression) {
        result->append(lowerExpressionToSharedAst(*module.main.returnExpression));
    }
    block->append(std::move(result));
    main->append(std::move(block));
    program.append(std::move(main));
    const auto validation = volt::frontend::validateAst(module.frontendAst);
    if (!validation.valid()) {
        const auto& diagnostic = validation.diagnostics.front();
        throw std::runtime_error(diagnostic.code + ": " + diagnostic.message);
    }
    return module;
}

volt::sema::Type inferExpressionType(const AstExpression& expression,
                                           volt::sema::DiagnosticBag& diagnostics) {
    using volt::sema::Type;
    using volt::sema::TypeKind;
    const Type i32{TypeKind::I32};

    if (expression.kind == AstExprKind::Integer) {
        if (expression.integer < 0 || expression.integer > 2147483647LL) {
            diagnostics.error("VSEMA101", "integer literal is outside the signed i32 range");
            return {};
        }
        return i32;
    }

    if (!expression.left) {
        diagnostics.error("VSEMA102", "expression is missing an operand");
        return {};
    }

    const Type left = inferExpressionType(*expression.left, diagnostics);
    if (expression.kind == AstExprKind::Negate) {
        if (!left.isNumeric()) {
            diagnostics.error("VSEMA103", "unary negation requires a numeric operand");
            return {};
        }
        return left;
    }

    if (expression.kind == AstExprKind::Add || expression.kind == AstExprKind::Subtract ||
        expression.kind == AstExprKind::Multiply || expression.kind == AstExprKind::Divide) {
        if (!expression.right) {
            diagnostics.error("VSEMA104", "binary expression is missing its right operand");
            return {};
        }
        const Type right = inferExpressionType(*expression.right, diagnostics);
        if (!left.isNumeric() || !right.isNumeric() ||
            (!volt::sema::canImplicitlyConvert(left, right) &&
             !volt::sema::canImplicitlyConvert(right, left))) {
            diagnostics.error("VSEMA105", "arithmetic operands have incompatible types");
            return {};
        }
        return i32;
    }

    diagnostics.error("VSEMA106", "unsupported expression node");
    return {};
}


using BasicExpressionEnvironment =
    std::unordered_map<std::string, std::unique_ptr<AstExpression>>;
using BasicMutabilityMap = std::unordered_map<std::string, bool>;

struct InlineFunction {
    const volt::frontend::AstNode* declaration = nullptr;
    std::vector<const volt::frontend::AstNode*> parameters;
    const volt::frontend::AstNode* body = nullptr;
};

std::unique_ptr<AstExpression> cloneExpression(const AstExpression& expression) {
    auto copy = std::make_unique<AstExpression>();
    copy->kind = expression.kind;
    copy->integer = expression.integer;
    copy->span = expression.span;
    if (expression.left) copy->left = cloneExpression(*expression.left);
    if (expression.right) copy->right = cloneExpression(*expression.right);
    return copy;
}

std::unique_ptr<AstExpression> lowerBasicExpression(
    const volt::frontend::AstNode& node,
    const BasicExpressionEnvironment& environment,
    const std::unordered_map<std::string, InlineFunction>& functions,
    std::unordered_set<std::string>& callStack,
    std::size_t depth = 0) {
    using volt::frontend::AstKind;
    if (depth > 64) throw std::runtime_error("VLOWER020: inline expansion exceeds 64 nested calls");

    if (node.kind == AstKind::LiteralExpr) {
        std::int64_t value = 0;
        const auto parsed = std::from_chars(node.value.data(),
            node.value.data() + node.value.size(), value, 10);
        if (parsed.ec != std::errc{} || parsed.ptr != node.value.data() + node.value.size() ||
            value < 0 || value > std::numeric_limits<std::int32_t>::max()) {
            throw std::runtime_error("VLOWER021: only non-negative signed-i32 integer literals are supported by RV64 lowering");
        }
        return astInteger(value, node.span);
    }
    if (node.kind == AstKind::IdentifierExpr) {
        const auto found = environment.find(node.value);
        if (found == environment.end())
            throw std::runtime_error("VLOWER022: identifier '" + node.value + "' has no compile-time value");
        return cloneExpression(*found->second);
    }
    if (node.kind == AstKind::UnaryExpr) {
        if (node.children.size() != 1)
            throw std::runtime_error("VLOWER023: malformed unary expression");
        auto operand = lowerBasicExpression(*node.children.front(), environment, functions, callStack, depth + 1);
        if (node.value == "+") return operand;
        if (node.value == "-") return astUnary(AstExprKind::Negate, std::move(operand), node.span);
        throw std::runtime_error("VLOWER024: unsupported unary operator '" + node.value + "'");
    }
    if (node.kind == AstKind::BinaryExpr) {
        if (node.children.size() != 2)
            throw std::runtime_error("VLOWER025: malformed binary expression");
        auto left = lowerBasicExpression(*node.children[0], environment, functions, callStack, depth + 1);
        auto right = lowerBasicExpression(*node.children[1], environment, functions, callStack, depth + 1);
        AstExprKind operation;
        if (node.value == "+") operation = AstExprKind::Add;
        else if (node.value == "-") operation = AstExprKind::Subtract;
        else if (node.value == "*") operation = AstExprKind::Multiply;
        else if (node.value == "/") operation = AstExprKind::Divide;
        else throw std::runtime_error("VLOWER026: operator '" + node.value + "' is not supported by the RV64 entry backend");
        return astBinary(operation, std::move(left), std::move(right), node.span);
    }
    if (node.kind == AstKind::CallExpr) {
        if (node.children.empty() || node.children.front()->kind != AstKind::IdentifierExpr)
            throw std::runtime_error("VLOWER027: only direct calls to local Volt functions can be inlined");
        const std::string name = node.children.front()->value;
        const auto function = functions.find(name);
        if (function == functions.end())
            throw std::runtime_error("VLOWER028: function '" + name + "' is not available for inline lowering");
        if (callStack.contains(name))
            throw std::runtime_error("VLOWER029: recursive function '" + name + "' cannot be inlined");
        const auto& info = function->second;
        if (node.children.size() - 1 != info.parameters.size())
            throw std::runtime_error("VLOWER030: function '" + name + "' argument count mismatch");
        if (info.body == nullptr || info.body->children.size() != 1 ||
            info.body->children.front()->kind != AstKind::ReturnStmt ||
            info.body->children.front()->children.size() != 1) {
            throw std::runtime_error("VLOWER031: inline functions must contain exactly one return expression");
        }
        BasicExpressionEnvironment local;
        for (const auto& [key, value] : environment)
            local.emplace(key, cloneExpression(*value));
        for (std::size_t i = 0; i < info.parameters.size(); ++i) {
            const auto& parameter = *info.parameters[i];
            if (parameter.children.size() != 1 ||
                parameter.children.front()->kind != AstKind::TypeExpr ||
                parameter.children.front()->value != "i32") {
                throw std::runtime_error("VLOWER032: inline function parameters must use i32");
            }
            local[parameter.value] = lowerBasicExpression(
                *node.children[i + 1], environment, functions, callStack, depth + 1);
        }
        const auto& declaration = *info.declaration;
        bool returnsI32 = false;
        for (const auto& child : declaration.children) {
            if (child->kind == AstKind::TypeExpr) {
                returnsI32 = child->value == "i32";
                break;
            }
        }
        if (!returnsI32)
            throw std::runtime_error("VLOWER033: inline functions must return i32");
        callStack.insert(name);
        auto result = lowerBasicExpression(
            *info.body->children.front()->children.front(), local, functions, callStack, depth + 1);
        callStack.erase(name);
        return result;
    }
    throw std::runtime_error("VLOWER034: AST expression '" +
        std::string(volt::frontend::astKindName(node.kind)) + "' is not supported by the current RV64 backend");
}

[[maybe_unused]] std::unique_ptr<AstExpression> lowerBasicProgram(const volt::frontend::AstProgram& program) {
    using volt::frontend::AstKind;
    if (program.root == nullptr || program.root->kind != AstKind::Program)
        throw std::runtime_error("VLOWER035: Basic source has no valid Program AST");

    std::unordered_map<std::string, InlineFunction> functions;
    const volt::frontend::AstNode* main = nullptr;
    for (const auto& child : program.root->children) {
        if (child->kind == AstKind::FunctionDecl) {
            InlineFunction info;
            info.declaration = child.get();
            for (const auto& part : child->children) {
                if (part->kind == AstKind::ParameterDecl) info.parameters.push_back(part.get());
                else if (part->kind == AstKind::BlockStmt) info.body = part.get();
            }
            if (!functions.emplace(child->value, std::move(info)).second)
                throw std::runtime_error("VLOWER036: duplicate function declaration '" + child->value + "'");
        } else if (child->kind == AstKind::MainDecl) {
            if (main != nullptr) throw std::runtime_error("VLOWER037: multiple @main declarations");
            main = child.get();
        }
    }
    if (main == nullptr) throw std::runtime_error("VLOWER038: missing @main declaration");

    BasicExpressionEnvironment environment;
    BasicMutabilityMap mutability;
    std::unordered_set<std::string> callStack;
    for (const auto& child : program.root->children) {
        if (child->kind != AstKind::ConstantDecl && child->kind != AstKind::VariableDecl) continue;
        const bool isVariable = child->kind == AstKind::VariableDecl;
        std::size_t initializerIndex = 0;
        if (!child->children.empty() && child->children.front()->kind == AstKind::TypeExpr) {
            if (child->children.front()->value != "i32")
                throw std::runtime_error("VLOWER039: current RV64 backend supports only i32 declarations");
            initializerIndex = 1;
        }
        if (child->children.size() <= initializerIndex)
            throw std::runtime_error("VLOWER040: global declaration '" + child->value + "' needs a compile-time initializer");
        environment[child->value] = lowerBasicExpression(
            *child->children[initializerIndex], environment, functions, callStack);
        mutability[child->value] = isVariable;
    }

    if (main->children.empty()) return astInteger(0);
    if (main->children.size() != 1 || main->children.front()->kind != AstKind::BlockStmt)
        throw std::runtime_error("VLOWER041: @main must contain one block");
    const auto& block = *main->children.front();
    for (std::size_t i = 0; i < block.children.size(); ++i) {
        const auto& statement = *block.children[i];
        if (statement.kind == AstKind::ConstantDecl || statement.kind == AstKind::VariableDecl) {
            const bool isVariable = statement.kind == AstKind::VariableDecl;
            std::size_t initializerIndex = 0;
            if (!statement.children.empty() && statement.children.front()->kind == AstKind::TypeExpr) {
                if (statement.children.front()->value != "i32")
                    throw std::runtime_error("VLOWER042: current RV64 backend supports only i32 declarations");
                initializerIndex = 1;
            }
            if (statement.children.size() <= initializerIndex)
                throw std::runtime_error("VLOWER043: local declaration '" + statement.value + "' needs an initializer");
            environment[statement.value] = lowerBasicExpression(
                *statement.children[initializerIndex], environment, functions, callStack);
            mutability[statement.value] = isVariable;
            continue;
        }
        if (statement.kind == AstKind::AssignmentStmt) {
            if (statement.children.size() != 2 ||
                statement.children.front()->kind != AstKind::IdentifierExpr)
                throw std::runtime_error("VLOWER044: only direct variable assignments can be lowered");
            const std::string name = statement.children.front()->value;
            const auto found = environment.find(name);
            if (found == environment.end() || !mutability[name])
                throw std::runtime_error("VLOWER045: assignment target '" + name + "' is not a mutable local/global variable");
            environment[name] = lowerBasicExpression(
                *statement.children[1], environment, functions, callStack);
            continue;
        }
        if (statement.kind == AstKind::ReturnStmt) {
            if (i + 1 != block.children.size())
                throw std::runtime_error("VLOWER046: no statements may follow the @main return");
            if (statement.children.size() != 1)
                throw std::runtime_error("VLOWER047: @main must return one i32 expression");
            return lowerBasicExpression(*statement.children.front(), environment, functions, callStack);
        }
        if (statement.kind == AstKind::IfStmt) {
            if (i + 1 != block.children.size())
                throw std::runtime_error("VLOWER049: constant if/else must be the final @main statement");
            if (program.root->children.size() != 1 || program.root->children.front()->kind != AstKind::MainDecl)
                throw std::runtime_error("VLOWER050: constant if/else lowering currently requires a single @main declaration");

            // Build and verify the shared CFG first. The current RV64 entry ABI
            // can then compile a constant condition by selecting its proven arm.
            const auto cfgFunction = volt::ir::cfg::lowerIfElseAst(program);
            const auto cfgVerification = volt::ir::cfg::verify(cfgFunction);
            if (!cfgVerification.valid())
                throw std::runtime_error("VCFGLOW016: generated if/else CFG failed verification");

            const auto entry = std::find_if(cfgFunction.blocks.begin(), cfgFunction.blocks.end(),
                [&](const auto& candidate) { return candidate.id == cfgFunction.entry; });
            if (entry == cfgFunction.blocks.end() ||
                entry->terminator.kind != volt::ir::cfg::TerminatorKind::ConditionalBranch)
                throw std::runtime_error("VCFGLOW017: expected a verified conditional entry block");

            std::unordered_map<volt::ir::cfg::ValueId, std::int64_t> conditionValues;
            for (const auto& instruction : entry->instructions) {
                if (instruction.op == volt::ir::cfg::Op::Constant) {
                    conditionValues.emplace(instruction.result, instruction.immediate);
                    continue;
                }
                const auto lhs = conditionValues.find(instruction.lhs);
                if (lhs == conditionValues.end())
                    throw std::runtime_error("VCFGLOW018: if condition uses an undefined constant operand");
                if (instruction.op == volt::ir::cfg::Op::Negate) {
                    conditionValues.emplace(instruction.result, -lhs->second);
                    continue;
                }
                const auto rhs = conditionValues.find(instruction.rhs);
                if (rhs == conditionValues.end())
                    throw std::runtime_error("VCFGLOW018: if condition uses an undefined constant operand");
                std::int64_t result = 0;
                switch (instruction.op) {
                case volt::ir::cfg::Op::Add: result = lhs->second + rhs->second; break;
                case volt::ir::cfg::Op::Subtract: result = lhs->second - rhs->second; break;
                case volt::ir::cfg::Op::Multiply: result = lhs->second * rhs->second; break;
                case volt::ir::cfg::Op::Divide:
                    if (rhs->second == 0)
                        throw std::runtime_error("VCFGLOW013: division by zero in constant if condition");
                    result = lhs->second / rhs->second;
                    break;
                case volt::ir::cfg::Op::CompareLess:
                    result = lhs->second < rhs->second ? 1 : 0;
                    break;
                case volt::ir::cfg::Op::CompareEqual:
                    result = lhs->second == rhs->second ? 1 : 0;
                    break;
                case volt::ir::cfg::Op::CompareNotEqual:
                    result = lhs->second != rhs->second ? 1 : 0;
                    break;
                case volt::ir::cfg::Op::CompareLessEqual:
                    result = lhs->second <= rhs->second ? 1 : 0;
                    break;
                case volt::ir::cfg::Op::CompareGreater:
                    result = lhs->second > rhs->second ? 1 : 0;
                    break;
                case volt::ir::cfg::Op::CompareGreaterEqual:
                    result = lhs->second >= rhs->second ? 1 : 0;
                    break;
                default:
                    throw std::runtime_error("VCFGLOW019: unsupported instruction in constant if condition");
                }
                conditionValues.emplace(instruction.result, result);
            }
            const auto condition = conditionValues.find(entry->terminator.condition);
            if (condition == conditionValues.end())
                throw std::runtime_error("VCFGLOW020: conditional branch value is undefined");
            const bool takeThen = condition->second != 0;
            const auto chosenBlockId = takeThen ? entry->terminator.true_target : entry->terminator.false_target;
            const auto chosenBlock = std::find_if(cfgFunction.blocks.begin(), cfgFunction.blocks.end(),
                [&](const auto& candidate) { return candidate.id == chosenBlockId; });
            if (chosenBlock == cfgFunction.blocks.end() ||
                chosenBlock->terminator.kind != volt::ir::cfg::TerminatorKind::Return)
                throw std::runtime_error("VCFGLOW021: selected if/else arm does not return");

            const auto& chosenAstArm = *statement.children[takeThen ? 1U : 2U];
            if (chosenAstArm.kind != AstKind::BlockStmt || chosenAstArm.children.size() != 1 ||
                chosenAstArm.children.front()->kind != AstKind::ReturnStmt ||
                chosenAstArm.children.front()->children.size() != 1)
                throw std::runtime_error("VCFGLOW022: selected if/else arm must contain one i32 return");
            return lowerBasicExpression(
                *chosenAstArm.children.front()->children.front(), environment, functions, callStack);
        }
        throw std::runtime_error("VLOWER048: control-flow or statement kind '" +
            std::string(volt::frontend::astKindName(statement.kind)) +
            "' is not supported by the current linear RV64 backend");
    }
    return astInteger(0);
}

void typeCheck(const VoltAstModule& module) {
    using namespace volt::sema;
    DiagnosticBag diagnostics;
    ScopeStack moduleScope;
    const Symbol entryPoint{"main", SymbolKind::Function, {TypeKind::I32}, {}, false};

    if (!moduleScope.declare(entryPoint, diagnostics)) {
        diagnostics.error("VSEMA107", "failed to register the @main entry point");
    }
    const Symbol* resolvedEntry = moduleScope.lookup("main");
    if (!resolvedEntry) diagnostics.error("VSEMA108", "unresolved @main entry point");

    if (module.main.returnType != VoltType::I32) {
        diagnostics.error("VSEMA109", "@main must return i32 in the current compiler ABI");
    }
    if (!module.main.returnExpression) {
        diagnostics.error("VSEMA110", "@main has no return expression");
    } else {
        const Type expressionType = inferExpressionType(*module.main.returnExpression, diagnostics);
        if (resolvedEntry) {
            const Symbol returnValue{"@main return", SymbolKind::Variable,
                                     resolvedEntry->type, {}, true};
            (void)isAssignable(returnValue, expressionType, diagnostics);
        }
    }

    if (diagnostics.hasErrors()) {
        throw std::runtime_error(diagnostics.all().front().message);
    }
}

std::int32_t evaluateIr(const VoltIrModule& module) {
    std::vector<std::int64_t> values;
    values.reserve(module.instructions.size());
    constexpr std::int64_t minI32 = -2147483648LL;
    constexpr std::int64_t maxI32 = 2147483647LL;
    const auto checked = [&](std::int64_t value) -> std::int64_t {
        if (value < minI32 || value > maxI32) throw std::runtime_error("integer expression overflows signed i32");
        return value;
    };
    for (std::size_t i = 0; i < module.instructions.size(); ++i) {
        const auto& instruction = module.instructions[i];
        std::int64_t value = 0;
        switch (instruction.opcode) {
        case IrOpcode::ConstantI32:
            value = instruction.immediate;
            break;
        case IrOpcode::NegateI32:
            value = checked(-values.at(instruction.lhs));
            break;
        case IrOpcode::AddI32:
            value = checked(values.at(instruction.lhs) + values.at(instruction.rhs));
            break;
        case IrOpcode::SubtractI32:
            value = checked(values.at(instruction.lhs) - values.at(instruction.rhs));
            break;
        case IrOpcode::MultiplyI32:
            value = checked(values.at(instruction.lhs) * values.at(instruction.rhs));
            break;
        case IrOpcode::DivideI32: {
            const auto divisor = values.at(instruction.rhs);
            const auto dividend = values.at(instruction.lhs);
            if (divisor == 0) throw std::runtime_error("division by zero in constant expression");
            if (dividend == minI32 && divisor == -1) throw std::runtime_error("integer expression overflows signed i32");
            value = dividend / divisor;
            break;
        }
        }
        values.push_back(value);
    }
    if (module.returnValue >= values.size()) throw std::runtime_error("IR verifier: return value is not defined");
    return static_cast<std::int32_t>(values[module.returnValue]);
}

VoltIrModule lowerToTypedIr(const VoltAstModule& module) {
    typeCheck(module);

    // The production compiler now consumes the shared AST -> typed IR pipeline.
    const auto sharedFunction = volt::ir::lowerAst(module.frontendAst, "main");

    VoltIrModule ir;
    std::unordered_map<std::uint32_t, std::uint32_t> valueIndices;
    for (const auto& instruction : sharedFunction.instructions) {
        if (instruction.op == volt::ir::Op::Return) {
            if (instruction.lhs == 0)
                throw std::runtime_error("the current RV64 entry ABI requires an i32 return value");
            const auto found = valueIndices.find(instruction.lhs);
            if (found == valueIndices.end())
                throw std::runtime_error("shared IR return references an unknown value");
            ir.returnValue = found->second;
            continue;
        }

        IrInstruction lowered{};
        lowered.type = VoltType::I32;
        if (instruction.op == volt::ir::Op::Constant) {
            lowered.opcode = IrOpcode::ConstantI32;
            lowered.immediate = static_cast<std::int32_t>(instruction.immediate);
        } else {
            const auto lhs = valueIndices.find(instruction.lhs);
            if (lhs == valueIndices.end())
                throw std::runtime_error("shared IR left operand is not available during lowering");
            lowered.lhs = lhs->second;
            switch (instruction.op) {
            case volt::ir::Op::Negate:
                lowered.opcode = IrOpcode::NegateI32;
                break;
            case volt::ir::Op::Add:
                lowered.opcode = IrOpcode::AddI32;
                break;
            case volt::ir::Op::Subtract:
                lowered.opcode = IrOpcode::SubtractI32;
                break;
            case volt::ir::Op::Multiply:
                lowered.opcode = IrOpcode::MultiplyI32;
                break;
            case volt::ir::Op::Divide:
                lowered.opcode = IrOpcode::DivideI32;
                break;
            case volt::ir::Op::Constant:
            case volt::ir::Op::Return:
                throw std::runtime_error("unexpected shared IR opcode during RV64 lowering");
            }
            if (instruction.op == volt::ir::Op::Add ||
                instruction.op == volt::ir::Op::Subtract ||
                instruction.op == volt::ir::Op::Multiply ||
                instruction.op == volt::ir::Op::Divide) {
                const auto rhs = valueIndices.find(instruction.rhs);
                if (rhs == valueIndices.end())
                    throw std::runtime_error("shared IR right operand is not available during lowering");
                lowered.rhs = rhs->second;
            }
        }

        const auto index = static_cast<std::uint32_t>(ir.instructions.size());
        ir.instructions.push_back(lowered);
        valueIndices.emplace(instruction.result, index);
    }

    ir.foldedReturn = evaluateIr(ir);
    return ir;
}

void verifyIr(const VoltIrModule& module) {
    if (module.instructions.empty() || module.returnValue >= module.instructions.size()) {
        throw std::runtime_error("IR verifier: invalid entry return value");
    }
    for (std::size_t i = 0; i < module.instructions.size(); ++i) {
        const auto& instruction = module.instructions[i];
        if (instruction.type != VoltType::I32) throw std::runtime_error("IR verifier: unsupported value type");
        if (instruction.opcode != IrOpcode::ConstantI32 && instruction.lhs >= i) {
            throw std::runtime_error("IR verifier: operand must be defined before use");
        }
        if ((instruction.opcode == IrOpcode::AddI32 || instruction.opcode == IrOpcode::SubtractI32 ||
             instruction.opcode == IrOpcode::MultiplyI32 || instruction.opcode == IrOpcode::DivideI32) &&
            instruction.rhs >= i) {
            throw std::runtime_error("IR verifier: right operand must be defined before use");
        }
    }
    if (evaluateIr(module) != module.foldedReturn) {
        throw std::runtime_error("IR verifier: folded return value does not match instructions");
    }
}

struct IrOptimizationStats {
    std::size_t commonSubexpressions = 0;
    std::size_t deadInstructions = 0;
    std::size_t foldedInstructions = 0;
};

IrOptimizationStats optimizeIr(VoltIrModule& module) {
    verifyIr(module);
    IrOptimizationStats stats;
    const auto isBinary = [](IrOpcode opcode) {
        return opcode == IrOpcode::AddI32 || opcode == IrOpcode::SubtractI32 ||
               opcode == IrOpcode::MultiplyI32 || opcode == IrOpcode::DivideI32;
    };

    // CSE: remap operands first, then reuse identical pure IR operations.
    std::vector<std::uint32_t> valueMap(module.instructions.size());
    std::vector<IrInstruction> commoned;
    commoned.reserve(module.instructions.size());
    std::unordered_map<std::string, std::uint32_t> expressions;
    for (std::size_t i = 0; i < module.instructions.size(); ++i) {
        IrInstruction instruction = module.instructions[i];
        if (instruction.opcode != IrOpcode::ConstantI32) {
            instruction.lhs = valueMap.at(instruction.lhs);
        }
        if (isBinary(instruction.opcode)) {
            instruction.rhs = valueMap.at(instruction.rhs);
            if (instruction.opcode == IrOpcode::AddI32 || instruction.opcode == IrOpcode::MultiplyI32) {
                if (instruction.rhs < instruction.lhs) std::swap(instruction.lhs, instruction.rhs);
            }
        }
        const std::string key =
            std::to_string(static_cast<unsigned>(instruction.opcode)) + ":" +
            std::to_string(static_cast<unsigned>(instruction.type)) + ":" +
            std::to_string(instruction.lhs) + ":" + std::to_string(instruction.rhs) + ":" +
            std::to_string(instruction.immediate);
        const auto found = expressions.find(key);
        if (found != expressions.end()) {
            valueMap[i] = found->second;
            ++stats.commonSubexpressions;
        } else {
            const auto newValue = static_cast<std::uint32_t>(commoned.size());
            expressions.emplace(key, newValue);
            valueMap[i] = newValue;
            commoned.push_back(instruction);
        }
    }
    const std::uint32_t commonedReturn = valueMap.at(module.returnValue);

    // DCE: retain only the dependency graph reachable from the return value.
    std::vector<bool> live(commoned.size(), false);
    std::vector<std::uint32_t> worklist{commonedReturn};
    while (!worklist.empty()) {
        const auto value = worklist.back();
        worklist.pop_back();
        if (live.at(value)) continue;
        live[value] = true;
        const auto& instruction = commoned[value];
        if (instruction.opcode != IrOpcode::ConstantI32) worklist.push_back(instruction.lhs);
        if (isBinary(instruction.opcode)) worklist.push_back(instruction.rhs);
    }
    std::vector<std::uint32_t> liveMap(commoned.size(), 0);
    std::vector<IrInstruction> compacted;
    compacted.reserve(commoned.size());
    for (std::size_t i = 0; i < commoned.size(); ++i) {
        if (!live[i]) {
            ++stats.deadInstructions;
            continue;
        }
        IrInstruction instruction = commoned[i];
        if (instruction.opcode != IrOpcode::ConstantI32) instruction.lhs = liveMap[instruction.lhs];
        if (isBinary(instruction.opcode)) instruction.rhs = liveMap[instruction.rhs];
        liveMap[i] = static_cast<std::uint32_t>(compacted.size());
        compacted.push_back(instruction);
    }
    module.instructions = std::move(compacted);
    module.returnValue = liveMap.at(commonedReturn);

    // The current frontend's supported subset is compile-time constant i32.
    // Fold its verified return dependency graph to a single constant value.
    const std::int32_t folded = evaluateIr(module);
    if (module.instructions.size() > 1 ||
        module.instructions[0].opcode != IrOpcode::ConstantI32) {
        stats.foldedInstructions = module.instructions.size() - 1;
        IrInstruction constant{};
        constant.opcode = IrOpcode::ConstantI32;
        constant.type = VoltType::I32;
        constant.immediate = folded;
        module.instructions.assign(1, constant);
        module.returnValue = 0;
    }
    module.foldedReturn = folded;
    verifyIr(module);
    return stats;
}

#ifndef XZUFF_CHECKER_MODE
std::vector<std::uint8_t> generateRv64(const VoltIrModule& module) {
    verifyIr(module);
    // Gravity Kernel ABI v1: a0 = exit status, a7 = Exit syscall 0.
    // Linear-scan allocation uses caller/callee-saved temporaries because this
    // entry-point function makes no calls. x30/x31 are reserved spill scratch.
    constexpr std::array<std::uint32_t, 23> allocatable{
        5U, 6U, 7U, 8U, 9U, 11U, 12U, 13U, 14U, 15U, 16U,
        18U, 19U, 20U, 21U, 22U, 23U, 24U, 25U, 26U, 27U, 28U, 29U
    };
    struct SpillAction { std::uint32_t value; std::uint32_t reg; std::uint32_t slot; };
    struct InstructionAllocation {
        std::vector<SpillAction> spills;
        std::uint32_t destination = 0;
        int lhsRegister = -1;
        int rhsRegister = -1;
        int lhsSlot = -1;
        int rhsSlot = -1;
    };

    const std::size_t count = module.instructions.size();
    std::vector<std::size_t> lastUse(count);
    for (std::size_t i = 0; i < count; ++i) lastUse[i] = i;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& instruction = module.instructions[i];
        if (instruction.opcode != IrOpcode::ConstantI32) lastUse[instruction.lhs] = i;
        if (instruction.opcode == IrOpcode::AddI32 || instruction.opcode == IrOpcode::SubtractI32 ||
            instruction.opcode == IrOpcode::MultiplyI32 || instruction.opcode == IrOpcode::DivideI32) {
            lastUse[instruction.rhs] = i;
        }
    }
    // Keep the return value live until it is copied to the ABI return register.
    lastUse[module.returnValue] = count;

    std::vector<int> valueRegister(count, -1);
    std::vector<int> valueSlot(count, -1);
    std::vector<std::uint32_t> active;
    std::vector<std::uint32_t> freeRegisters(allocatable.rbegin(), allocatable.rend());
    std::vector<InstructionAllocation> plan(count);
    std::uint32_t spillSlotCount = 0;

    for (std::size_t i = 0; i < count; ++i) {
        auto& allocation = plan[i];
        for (auto it = active.begin(); it != active.end();) {
            if (lastUse[*it] < i) {
                freeRegisters.push_back(static_cast<std::uint32_t>(valueRegister[*it]));
                valueRegister[*it] = -1;
                it = active.erase(it);
            } else {
                ++it;
            }
        }

        if (freeRegisters.empty()) {
            auto victimIt = std::max_element(active.begin(), active.end(),
                [&](std::uint32_t left, std::uint32_t right) {
                    return lastUse[left] < lastUse[right];
                });
            if (victimIt == active.end()) {
                throw std::runtime_error("RV64 register allocator: no spill candidate");
            }
            const std::uint32_t victim = *victimIt;
            const auto reg = static_cast<std::uint32_t>(valueRegister[victim]);
            const auto slot = spillSlotCount++;
            allocation.spills.push_back(SpillAction{victim, reg, slot});
            valueRegister[victim] = -1;
            valueSlot[victim] = static_cast<int>(slot);
            active.erase(victimIt);
            freeRegisters.push_back(reg);
        }

        allocation.destination = freeRegisters.back();
        freeRegisters.pop_back();

        const auto getSource = [&](std::uint32_t value, int& sourceReg, int& sourceSlot) {
            if (valueRegister[value] >= 0) sourceReg = valueRegister[value];
            else if (valueSlot[value] >= 0) sourceSlot = valueSlot[value];
            else throw std::runtime_error("RV64 register allocator: source value has no location");
        };
        const auto& instruction = module.instructions[i];
        if (instruction.opcode != IrOpcode::ConstantI32) getSource(instruction.lhs, allocation.lhsRegister, allocation.lhsSlot);
        if (instruction.opcode == IrOpcode::AddI32 || instruction.opcode == IrOpcode::SubtractI32 ||
            instruction.opcode == IrOpcode::MultiplyI32 || instruction.opcode == IrOpcode::DivideI32) {
            getSource(instruction.rhs, allocation.rhsRegister, allocation.rhsSlot);
        }
        valueRegister[i] = static_cast<int>(allocation.destination);
        valueSlot[i] = -1;
        active.push_back(static_cast<std::uint32_t>(i));
    }

    const std::uint32_t frameBytes = ((spillSlotCount * 4U + 15U) / 16U) * 16U;
    if (frameBytes > 2032U) {
        throw std::runtime_error("RV64 register allocator: spill frame exceeds the current 2032-byte stack-offset limit");
    }

    std::vector<std::uint8_t> code;
    const auto emit = [&code](std::uint32_t instruction) {
        code.push_back(static_cast<std::uint8_t>(instruction & 0xFFU));
        code.push_back(static_cast<std::uint8_t>((instruction >> 8U) & 0xFFU));
        code.push_back(static_cast<std::uint8_t>((instruction >> 16U) & 0xFFU));
        code.push_back(static_cast<std::uint8_t>((instruction >> 24U) & 0xFFU));
    };
    const auto emitI32 = [&](std::uint32_t rd, std::int32_t immediate) {
        const std::int64_t value = immediate;
        const std::int64_t upper = (value + 0x800) >> 12;
        const std::int64_t lower = value - (upper * 4096);
        if (upper == 0) {
            emit((static_cast<std::uint32_t>(lower) & 0xFFFU) << 20U | (rd << 7U) | 0x13U);
        } else {
            const auto upper20 = static_cast<std::uint32_t>(upper) & 0xFFFFFU;
            emit((upper20 << 12U) | (rd << 7U) | 0x37U);
            if (lower != 0) {
                const auto lower12 = static_cast<std::uint32_t>(lower) & 0xFFFU;
                emit((lower12 << 20U) | (rd << 15U) | (rd << 7U) | 0x1BU);
            }
        }
    };
    const auto emitR = [&](std::uint32_t rd, std::uint32_t rs1, std::uint32_t rs2,
                           std::uint32_t funct3, std::uint32_t funct7) {
        emit((funct7 << 25U) | (rs2 << 20U) | (rs1 << 15U) |
             (funct3 << 12U) | (rd << 7U) | 0x3BU); // OP-32: preserve signed i32 results
    };
    const auto emitStackAdjust = [&](std::uint32_t amount, bool subtract) {
        const std::uint32_t immediate = subtract ? (0U - amount) & 0xFFFU : amount & 0xFFFU;
        emit((immediate << 20U) | (2U << 15U) | (2U << 7U) | 0x13U); // addi sp, sp, +/-frame
    };
    const auto emitStoreWord = [&](std::uint32_t source, std::uint32_t offset) {
        const std::uint32_t imm = offset & 0xFFFU;
        emit(((imm >> 5U) << 25U) | (source << 20U) | (2U << 15U) |
             (2U << 12U) | ((imm & 0x1FU) << 7U) | 0x23U); // sw source, offset(sp)
    };
    const auto emitLoadWord = [&](std::uint32_t destination, std::uint32_t offset) {
        emit(((offset & 0xFFFU) << 20U) | (2U << 15U) | (2U << 12U) |
             (destination << 7U) | 0x03U); // lw destination, offset(sp)
    };

    if (count == 1 && module.instructions[0].opcode == IrOpcode::ConstantI32) {
        emitI32(10U, module.foldedReturn);
        emit((17U << 7U) | 0x13U);
        emit(0x00000073U);
        return code;
    }
    if (frameBytes != 0) emitStackAdjust(frameBytes, true);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& instruction = module.instructions[i];
        const auto& allocation = plan[i];
        for (const auto& spill : allocation.spills) {
            emitStoreWord(spill.reg, spill.slot * 4U);
        }
        std::uint32_t rs1 = static_cast<std::uint32_t>(allocation.lhsRegister);
        std::uint32_t rs2 = static_cast<std::uint32_t>(allocation.rhsRegister);
        if (allocation.lhsSlot >= 0) {
            emitLoadWord(30U, static_cast<std::uint32_t>(allocation.lhsSlot) * 4U);
            rs1 = 30U;
        }
        if (allocation.rhsSlot >= 0) {
            if (instruction.rhs == instruction.lhs && allocation.lhsSlot >= 0) {
                rs2 = 30U;
            } else {
                emitLoadWord(31U, static_cast<std::uint32_t>(allocation.rhsSlot) * 4U);
                rs2 = 31U;
            }
        }
        const std::uint32_t rd = allocation.destination;
        switch (instruction.opcode) {
        case IrOpcode::ConstantI32:
            emitI32(rd, instruction.immediate);
            break;
        case IrOpcode::NegateI32:
            emitR(rd, 0U, rs1, 0U, 0x20U);
            break;
        case IrOpcode::AddI32:
            emitR(rd, rs1, rs2, 0U, 0U);
            break;
        case IrOpcode::SubtractI32:
            emitR(rd, rs1, rs2, 0U, 0x20U);
            break;
        case IrOpcode::MultiplyI32:
            emitR(rd, rs1, rs2, 0U, 0x01U);
            break;
        case IrOpcode::DivideI32:
            emitR(rd, rs1, rs2, 4U, 0x01U);
            break;
        }
    }
    const auto returnReg = valueRegister[module.returnValue];
    if (returnReg >= 0) {
        emit((static_cast<std::uint32_t>(returnReg) << 15U) | (10U << 7U) | 0x13U); // addi a0, result, 0
    } else {
        const auto slot = valueSlot[module.returnValue];
        if (slot < 0) throw std::runtime_error("RV64 register allocator: return value has no location");
        emitLoadWord(30U, static_cast<std::uint32_t>(slot) * 4U);
        emit((30U << 15U) | (10U << 7U) | 0x13U);
    }
    if (frameBytes != 0) emitStackAdjust(frameBytes, false);
    emit((17U << 7U) | 0x13U); // addi a7, zero, Exit syscall 0
    emit(0x00000073U); // ecall
    return code;
}

void writeLe(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value, std::size_t width) {
    if (offset + width > bytes.size()) throw std::runtime_error("internal .exl layout overflow");
    for (std::size_t i = 0; i < width; ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>((value >> (8U * i)) & 0xFFU);
    }
}

std::vector<std::uint8_t> makeGravityXexe(const std::vector<std::uint8_t>& code) {
    // OpenXzuff .exl v1 header: magic[8], version:u16, header_size:u16,
    // architecture:u16 (1 = RV64), ABI version:u16, entry_offset:u64,
    // code_size:u32, flags:u32. All integer fields are little-endian.
    constexpr std::size_t headerSize = 32;
    std::vector<std::uint8_t> executable(headerSize + code.size(), 0);
    const std::array<std::uint8_t, 8> magic{'X','Z','X','E','X','E','1',0};
    for (std::size_t i = 0; i < magic.size(); ++i) executable[i] = magic[i];
    writeLe(executable, 8, 1, 2); // format version
    writeLe(executable, 10, headerSize, 2);
    writeLe(executable, 12, 1, 2); // RV64
    writeLe(executable, 14, 1, 2); // Gravity Kernel ABI v1
    writeLe(executable, 16, headerSize, 8); // entry offset from start of file
    writeLe(executable, 24, code.size(), 4);
    writeLe(executable, 28, 0, 4); // flags reserved; must be zero in v1
    for (std::size_t i = 0; i < code.size(); ++i) executable[headerSize + i] = code[i];
    return executable;
}

int selfTest() {
    const auto emitReturn = [](std::int32_t value) {
        VoltIrModule module;
        IrInstruction constant{};
        constant.opcode = IrOpcode::ConstantI32;
        constant.type = VoltType::I32;
        constant.immediate = value;
        module.instructions.push_back(constant);
        module.returnValue = 0;
        module.foldedReturn = value;
        return generateRv64(module);
    };
    auto precedenceAst = astBinary(
        AstExprKind::Add,
        astInteger(2),
        astBinary(AstExprKind::Multiply, astInteger(5), astInteger(8)));
    const auto precedenceIr = lowerToTypedIr(buildAstForSupportedMain(std::move(precedenceAst)));
    verifyIr(precedenceIr);
    if (precedenceIr.instructions.size() != 5 || precedenceIr.foldedReturn != 42 ||
        precedenceIr.instructions[3].opcode != IrOpcode::MultiplyI32 ||
        precedenceIr.instructions[4].opcode != IrOpcode::AddI32) {
        std::cerr << "FAIL: typed IR preserves expression operations and precedence\n";
        return 1;
    }
    auto unaryAst = astUnary(AstExprKind::Negate, astInteger(42));
    const auto unaryIr = lowerToTypedIr(buildAstForSupportedMain(std::move(unaryAst)));
    verifyIr(unaryIr);
    if (unaryIr.instructions.size() != 2 || unaryIr.foldedReturn != -42 ||
        unaryIr.instructions[1].opcode != IrOpcode::NegateI32) {
        std::cerr << "FAIL: typed IR preserves unary negation\n";
        return 1;
    }
    auto pressureAst = astInteger(1);
    for (int i = 0; i < 40; ++i) {
        pressureAst = astBinary(AstExprKind::Add, astInteger(1), std::move(pressureAst));
    }
    const auto pressureIr = lowerToTypedIr(buildAstForSupportedMain(std::move(pressureAst)));
    if (pressureIr.foldedReturn != 41) {
        std::cerr << "FAIL: register-pressure fixture constant result\n";
        return 1;
    }
    const auto pressureCode = generateRv64(pressureIr);
    bool hasSpillStore = false;
    bool hasSpillLoad = false;
    for (std::size_t i = 0; i + 3 < pressureCode.size(); i += 4) {
        const std::uint32_t instruction =
            static_cast<std::uint32_t>(pressureCode[i]) |
            (static_cast<std::uint32_t>(pressureCode[i + 1]) << 8U) |
            (static_cast<std::uint32_t>(pressureCode[i + 2]) << 16U) |
            (static_cast<std::uint32_t>(pressureCode[i + 3]) << 24U);
        hasSpillStore = hasSpillStore || (instruction & 0x7FU) == 0x23U;
        hasSpillLoad = hasSpillLoad || (instruction & 0x7FU) == 0x03U;
    }
    if (!hasSpillStore || !hasSpillLoad) {
        std::cerr << "FAIL: linear-scan allocator emits stack spill stores and reloads\n";
        return 1;
    }
    auto sharedAstFixture = buildAstForSupportedMain(
        astBinary(AstExprKind::Add, astInteger(19), astInteger(23)));
    const auto* sharedRoot = sharedAstFixture.frontendAst.root;
    if (!sharedRoot || sharedRoot->kind != volt::frontend::AstKind::Program ||
        sharedRoot->children.size() != 1 ||
        sharedRoot->children[0]->kind != volt::frontend::AstKind::MainDecl ||
        sharedRoot->children[0]->children.size() != 1 ||
        sharedRoot->children[0]->children[0]->kind != volt::frontend::AstKind::BlockStmt ||
        sharedRoot->children[0]->children[0]->children.size() != 1 ||
        sharedRoot->children[0]->children[0]->children[0]->kind != volt::frontend::AstKind::ReturnStmt ||
        sharedRoot->children[0]->children[0]->children[0]->children.size() != 1 ||
        sharedRoot->children[0]->children[0]->children[0]->children[0]->kind != volt::frontend::AstKind::BinaryExpr ||
        sharedRoot->children[0]->children[0]->children[0]->children[0]->children.size() != 2 ||
        sharedRoot->children[0]->children[0]->children[0]->children[0]->children[0]->value != "19" ||
        sharedRoot->children[0]->children[0]->children[0]->children[0]->children[1]->value != "23") {
        std::cerr << "FAIL: Volt Basic parser lowering creates the expected shared AST structure\n";
        return 1;
    }
    Parser locationParser(Lexer("@main { return 19 + 23; }").scan());
    auto locationExpression = locationParser.parseMainReturn();
    const auto locationAst = buildAstForSupportedMain(std::move(locationExpression));
    const auto* locationBinary = locationAst.frontendAst.root->children[0]->children[0]->children[0]->children[0].get();
    if (!locationBinary || locationBinary->kind != volt::frontend::AstKind::BinaryExpr ||
        locationBinary->span.beginLine != 1 || locationBinary->span.beginColumn != 19 ||
        locationBinary->span.endColumn != 20) {
        std::cerr << "FAIL: Volt Basic AST preserves operator source locations\n";
        return 1;
    }
    bool parserDiagnosticVerified = false;
    try {
        Parser malformedParser(Lexer("@main { return 7 + ; }").scan());
        (void)malformedParser.parseMainReturn();
    } catch (const ParserDiagnostic& diagnostic) {
        parserDiagnosticVerified = diagnostic.code == "VPARSE001" &&
                                   diagnostic.line == 1 && diagnostic.column == 20;
    }
    if (!parserDiagnosticVerified) {
        std::cerr << "FAIL: parser emits stable diagnostic code and source location\n";
        return 1;
    }
    VoltIrModule optimizerFixture;
    const auto addConstant = [&](std::int32_t value) {
        IrInstruction instruction{};
        instruction.opcode = IrOpcode::ConstantI32;
        instruction.type = VoltType::I32;
        instruction.immediate = value;
        optimizerFixture.instructions.push_back(instruction);
        return static_cast<std::uint32_t>(optimizerFixture.instructions.size() - 1);
    };
    const auto leftConstant = addConstant(3);
    const auto rightConstant = addConstant(4);
    IrInstruction firstAdd{};
    firstAdd.opcode = IrOpcode::AddI32;
    firstAdd.type = VoltType::I32;
    firstAdd.lhs = leftConstant;
    firstAdd.rhs = rightConstant;
    optimizerFixture.instructions.push_back(firstAdd);
    optimizerFixture.instructions.push_back(firstAdd); // duplicate expression for CSE
    IrInstruction deadMultiply{};
    deadMultiply.opcode = IrOpcode::MultiplyI32;
    deadMultiply.type = VoltType::I32;
    deadMultiply.lhs = leftConstant;
    deadMultiply.rhs = rightConstant;
    optimizerFixture.instructions.push_back(deadMultiply); // unused result for DCE
    optimizerFixture.returnValue = 3;
    optimizerFixture.foldedReturn = evaluateIr(optimizerFixture);
    const auto optimizerStats = optimizeIr(optimizerFixture);
    if (optimizerStats.commonSubexpressions != 1 || optimizerStats.deadInstructions != 1 ||
        optimizerFixture.instructions.size() != 1 ||
        optimizerFixture.instructions[0].opcode != IrOpcode::ConstantI32 ||
        optimizerFixture.foldedReturn != 7) {
        std::cerr << "FAIL: Volt optimizer CSE, DCE and constant folding\n";
        return 1;
    }
    const auto zero = emitReturn(0);
    const std::vector<std::uint8_t> expectedZero{0x13, 0x05, 0x00, 0x00, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
    if (zero != expectedZero) {
        std::cerr << "FAIL: RV64 instruction encoding for return 0\n";
        return 1;
    }
    const auto fortyTwo = emitReturn(42);
    const std::vector<std::uint8_t> expectedFortyTwo{0x13, 0x05, 0xA0, 0x02, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
    if (fortyTwo != expectedFortyTwo) {
        std::cerr << "FAIL: RV64 instruction encoding for return 42\n";
        return 1;
    }
    const auto large = emitReturn(65536);
    const std::vector<std::uint8_t> expectedLarge{0x37, 0x05, 0x01, 0x00, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
    if (large != expectedLarge) {
        std::cerr << "FAIL: RV64 instruction encoding for return 65536\n";
        return 1;
    }
    const auto negative = emitReturn(-2147483647 - 1);
    const std::vector<std::uint8_t> expectedNegative{0x37, 0x05, 0x00, 0x80, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
    if (negative != expectedNegative) {
        std::cerr << "FAIL: RV64 instruction encoding for INT32_MIN\n";
        return 1;
    }
    const auto maximum = emitReturn(2147483647);
    const std::vector<std::uint8_t> expectedMaximum{
        0x37, 0x05, 0x00, 0x80, // lui a0, 0x80000
        0x1B, 0x05, 0xF5, 0xFF, // addiw a0, a0, -1 (sign-extends to INT32_MAX)
        0x93, 0x08, 0x00, 0x00, // addi a7, zero, Exit syscall 0
        0x73, 0x00, 0x00, 0x00  // ecall
    };
    if (maximum != expectedMaximum) {
        std::cerr << "FAIL: RV64 instruction encoding for INT32_MAX\n";
        return 1;
    }
    std::cout << "Volt Lang compiler unit self-test: PASS\n";
    return 0;
}

#endif // XZUFF_CHECKER_MODE
} // namespace

#ifdef XZUFF_CHECKER_MODE
std::string jsonEscape(std::string_view value) {
    std::string escaped;
    for (unsigned char ch : value) {
        switch (ch) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if (ch < 0x20U) {
                constexpr char digits[] = "0123456789abcdef";
                escaped += "\\u00";
                escaped += digits[(ch >> 4U) & 0x0fU];
                escaped += digits[ch & 0x0fU];
            } else {
                escaped.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    return escaped;
}
#endif // XZUFF_CHECKER_MODE

int main(int argc, char** argv) {
    std::string inputPath;
    std::vector<std::string> pluginPaths;
#ifdef XZUFF_CHECKER_MODE
    bool json = false;
    if (argc == 2 && (std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h")) {
        std::cout << "Usage: volt-check [--json] <input.xl>\n";
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Volt Checker 0.2.0-dev\n";
        return 0;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--json") {
            json = true;
        } else if (arg == "--plugin") {
            if (i + 1 >= argc) {
                std::cerr << "volt-check: --plugin requires a module path\n";
                return 2;
            }
            pluginPaths.emplace_back(argv[++i]);
        } else if (arg.starts_with("--plugin=")) {
            pluginPaths.emplace_back(arg.substr(9));
        } else if (inputPath.empty()) {
            inputPath = std::string(arg);
        } else {
            std::cerr << "Usage: volt-check [--json] [--plugin <module>] <input.xl>\n";
            return 2;
        }
    }
    if (inputPath.empty()) {
        std::cerr << "Usage: volt-check [--json] [--plugin <module>] <input.xl>\n";
        return 2;
    }
#else
    if (argc == 2 && std::string_view(argv[1]) == "--self-test") return selfTest();
    if (argc == 2 && (std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h")) {
        std::cout << "Volt Compiler 0.2.0-dev (VCook nickname)\n"
                  << "Usage: volt-compiler [options] <input.xl> [-o <output.exl>]\n"
                  << "Options:\n"
                  << "  --version                 Print compiler version\n"
                  << "  --help                    Show this help\n"
                  << "  --print-targets           List supported code-generation targets\n"
                  << "  --target <triple>         Select a target (rv64-unknown-gravity)\n"
                  << "  --emit=exl                Emit a Gravity Kernel .exl executable\n"
                  << "  --check <input.xl>        Validate source without code generation\n"
                  << "  -o <output.exl>           Set output file\n"
                  << "  --plugin <module>         Load a trusted native plugin module\n"
                  << "Current frontend subset: @main with compile-time i32 arithmetic expressions.\n";
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Volt Compiler 0.2.0-dev (VCook nickname) (RV64 Gravity backend)\n";
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--print-targets") {
        std::cout << "rv64-unknown-gravity  Gravity Kernel RV64 ABI v1 (.exl)\n";
        return 0;
    }

    bool checkOnly = false;
    std::string target = "rv64-unknown-gravity";
    std::string emit = "exl";
    std::string outputPath;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--check") {
            // --check is a mode switch; the source remains a positional argument.
            // This permits options such as --plugin to appear before the source.
            checkOnly = true;
        } else if (arg == "-o") {
            if (i + 1 >= argc || !outputPath.empty()) {
                std::cerr << "volt-compiler: -o requires one output path\n";
                return 2;
            }
            outputPath = argv[++i];
        } else if (arg == "--plugin") {
            if (i + 1 >= argc) {
                std::cerr << "volt-compiler: --plugin requires a module path\n";
                return 2;
            }
            pluginPaths.emplace_back(argv[++i]);
        } else if (arg.starts_with("--plugin=")) {
            pluginPaths.emplace_back(arg.substr(9));
        } else if (arg == "--target") {
            if (i + 1 >= argc) {
                std::cerr << "volt-compiler: --target requires a target triple\n";
                return 2;
            }
            target = argv[++i];
        } else if (arg.starts_with("--target=")) {
            target = std::string(arg.substr(9));
        } else if (arg.starts_with("--emit=")) {
            emit = std::string(arg.substr(7));
        } else if (!arg.empty() && arg.front() == '-') {
            std::cerr << "volt-compiler: unknown option '" << arg << "'\n";
            return 2;
        } else if (inputPath.empty()) {
            inputPath = std::string(arg);
        } else if (outputPath.empty()) {
            outputPath = std::string(arg);
        } else {
            std::cerr << "volt-compiler: unexpected extra argument '" << arg << "'\n";
            return 2;
        }
    }
    if (inputPath.empty()) {
        std::cerr << "volt-compiler: missing input source file (use --help)\n";
        return 2;
    }
    if (target != "rv64-unknown-gravity" && target != "rv64-gravity") {
        std::cerr << "volt-compiler: unsupported target '" << target
                  << "'; available target: rv64-unknown-gravity\n";
        return 2;
    }
    if (emit != "exl") {
        std::cerr << "volt-compiler: unsupported output format '" << emit
                  << "'; this build supports --emit=exl\n";
        return 2;
    }
    if (!checkOnly && outputPath.empty()) {
        outputPath = inputPath.substr(0, inputPath.size() - (inputPath.ends_with(".xl") ? 3U : 0U)) + ".exl";
    }
    if (!checkOnly && !std::string_view(outputPath).ends_with(".exl")) {
        std::cerr << "volt-compiler: output file must use the .exl extension\n";
        return 2;
    }
#endif

    try {
        if (!std::string_view(inputPath).ends_with(".xl")) {
            throw std::runtime_error("Volt source files must use the .xl extension");
        }
        std::ifstream input(inputPath, std::ios::binary);
        if (!input) throw std::runtime_error("cannot open input source file");
        const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        volt::plugin::Context pluginContext;
        pluginContext.source_path = inputPath;
#ifndef XZUFF_CHECKER_MODE
        pluginContext.target = target;
#else
        pluginContext.target = "validation-only";
#endif
        auto& pluginRegistry = volt::plugin::Registry::global();
        for (const auto& pluginPath : pluginPaths) {
            std::string pluginError;
            if (!volt::plugin::load_dynamic_plugin(pluginRegistry, pluginPath, pluginError))
                throw std::runtime_error("cannot load plugin '" + pluginPath + "': " + pluginError);
        }
        pluginRegistry.freeze();
        const auto dispatchPlugins = [&](volt::plugin::Event event) {
            const std::size_t firstDiagnostic = pluginContext.diagnostics.size();
            pluginRegistry.dispatch(event, pluginContext);
            for (std::size_t i = firstDiagnostic; i < pluginContext.diagnostics.size(); ++i) {
                const auto& diagnostic = pluginContext.diagnostics[i];
                const char* severity = diagnostic.severity == volt::plugin::Severity::Error
                    ? "error"
                    : (diagnostic.severity == volt::plugin::Severity::Warning ? "warning" : "note");
                std::cerr << "Volt plugin " << severity << " [" << diagnostic.code
                          << "]: " << diagnostic.message << '\n';
                if (diagnostic.severity == volt::plugin::Severity::Error) {
                    throw std::runtime_error("plugin rejected compilation at " +
                                             std::string(volt::plugin::event_name(event)));
                }
            }
        };
#ifdef XZUFF_CHECKER_MODE
        const bool extendedBasicSource = source.find("@address_alias") == std::string::npos &&
            (source.find("module ") != std::string::npos ||
             source.find("import ") != std::string::npos ||
             source.find("function ") != std::string::npos ||
             source.find("constant ") != std::string::npos ||
             source.find("variable ") != std::string::npos ||
             source.find("if ") != std::string::npos ||
             source.find("while ") != std::string::npos);
        if (extendedBasicSource) {
            volt::frontend::BasicParser basicParser(volt::frontend::Lexer(source).scan());
            auto parsed = basicParser.parse();
            if (!parsed.valid()) {
                if (json) {
                    std::cout << "{\"ok\":false,\"file\":\"" << jsonEscape(inputPath)
                              << "\",\"diagnostics\":[";
                    for (std::size_t i = 0; i < parsed.diagnostics.size(); ++i) {
                        if (i != 0) std::cout << ",";
                        const auto& diagnostic = parsed.diagnostics[i];
                        std::cout << "{\"code\":\"" << jsonEscape(diagnostic.code)
                                  << "\",\"message\":\"" << jsonEscape(diagnostic.message)
                                  << "\",\"line\":" << diagnostic.span.beginLine
                                  << ",\"column\":" << diagnostic.span.beginColumn << "}";
                    }
                    std::cout << "]}\n";
                } else {
                    for (const auto& diagnostic : parsed.diagnostics) {
                        std::cerr << "Volt Lang check: FAIL (" << inputPath << "): "
                                  << diagnostic.code << ": " << diagnostic.message << '\n';
                    }
                }
                return 1;
            }
            const auto moduleGraph = volt::module::resolveModules(inputPath, parsed.program);
            if (!moduleGraph.valid()) {
                const auto& diagnostic = moduleGraph.diagnostics.front();
                if (json) {
                    std::cout << R"({"ok":false,"file":")" << jsonEscape(inputPath)
                              << R"(","diagnostics":[{"code":")" << jsonEscape(diagnostic.code)
                              << R"(","message":")" << jsonEscape(diagnostic.message)
                              << R"("}]})" << std::endl;
                } else {
                    std::cerr << "Volt module error [" << diagnostic.code << "]: "
                              << diagnostic.message << " (" << diagnostic.source.string() << ")"
                              << std::endl;
                }
                return 1;
            }
            dispatchPlugins(volt::plugin::Event::AfterParse);
            volt::sema::BasicSemanticAnalyzer analyzer;
            auto semantic = analyzer.analyze(parsed.program, {true, inputPath});
            dispatchPlugins(volt::plugin::Event::AfterSemanticAnalysis);
            if (json) {
                std::cout << "{\"ok\":" << (semantic.valid() ? "true" : "false")
                          << ",\"file\":\"" << jsonEscape(inputPath)
                          << "\",\"diagnostics\":[";
                for (std::size_t i = 0; i < semantic.diagnostics.size(); ++i) {
                    if (i != 0) std::cout << ",";
                    const auto& diagnostic = semantic.diagnostics[i];
                    const char* severity = diagnostic.severity == volt::sema::Diagnostic::Severity::Error
                        ? "error"
                        : (diagnostic.severity == volt::sema::Diagnostic::Severity::Warning ? "warning" : "note");
                    std::cout << "{\"severity\":\"" << severity
                              << "\",\"code\":\"" << jsonEscape(diagnostic.code)
                              << "\",\"message\":\"" << jsonEscape(diagnostic.message)
                              << "\",\"line\":" << diagnostic.location.line
                              << ",\"column\":" << diagnostic.location.column << "}";
                }
                std::cout << "]}\n";
            } else {
                for (const auto& diagnostic : semantic.diagnostics) {
                    const bool error = diagnostic.severity == volt::sema::Diagnostic::Severity::Error;
                    std::ostream& stream = error ? std::cerr : std::cout;
                    stream << "Volt Lang " << (error ? "error" : "warning") << " ["
                           << diagnostic.code << "]: " << diagnostic.message
                           << " at line " << diagnostic.location.line
                           << ", column " << diagnostic.location.column << '\n';
                }
                std::cout << "Volt Lang check: " << (semantic.valid() ? "PASS" : "FAIL")
                          << " (" << inputPath << ")\n";
            }
            return semantic.valid() ? 0 : 1;
        }
#endif
        std::unique_ptr<AstExpression> parsedExpression;
#ifndef XZUFF_CHECKER_MODE
        const bool extendedBasicSource = source.find("@address_alias") == std::string::npos &&
            (source.find("module ") != std::string::npos ||
             source.find("import ") != std::string::npos ||
             source.find("function ") != std::string::npos ||
             source.find("constant ") != std::string::npos ||
             source.find("variable ") != std::string::npos ||
             source.find("if ") != std::string::npos ||
             source.find("while ") != std::string::npos);
        bool semanticAlreadyChecked = false;
        if (extendedBasicSource) {
            volt::frontend::BasicParser basicParser(volt::frontend::Lexer(source).scan());
            auto parsed = basicParser.parse();
            if (!parsed.valid()) {
                const auto& diagnostic = parsed.diagnostics.front();
                throw std::runtime_error(diagnostic.code + ": " + diagnostic.message);
            }
            const auto moduleGraph = volt::module::resolveModules(inputPath, parsed.program);
            if (!moduleGraph.valid()) {
                const auto& diagnostic = moduleGraph.diagnostics.front();
                throw std::runtime_error(diagnostic.code + ": " + diagnostic.message);
            }
            dispatchPlugins(volt::plugin::Event::AfterParse);
            volt::sema::BasicSemanticAnalyzer analyzer;
            auto semantic = analyzer.analyze(parsed.program, {true, inputPath});
            if (!semantic.valid()) {
                for (const auto& diagnostic : semantic.diagnostics) {
                    if (diagnostic.severity == volt::sema::Diagnostic::Severity::Error)
                        throw std::runtime_error(diagnostic.code + ": " + diagnostic.message);
                }
            }
            dispatchPlugins(volt::plugin::Event::AfterSemanticAnalysis);
            parsedExpression = lowerBasicProgram(parsed.program);
            semanticAlreadyChecked = true;
        } else {
            Parser parser(Lexer(source).scan());
            parsedExpression = parser.parseMainReturn();
            dispatchPlugins(volt::plugin::Event::AfterParse);
        }
#else
        Parser parser(Lexer(source).scan());
        parsedExpression = parser.parseMainReturn();
        dispatchPlugins(volt::plugin::Event::AfterParse);
#endif
        const VoltAstModule ast = buildAstForSupportedMain(std::move(parsedExpression));
#ifndef XZUFF_CHECKER_MODE
        if (!semanticAlreadyChecked)
#endif
            dispatchPlugins(volt::plugin::Event::AfterSemanticAnalysis);
        dispatchPlugins(volt::plugin::Event::BeforeLowering);
        VoltIrModule ir = lowerToTypedIr(ast);
        dispatchPlugins(volt::plugin::Event::AfterLowering);
        verifyIr(ir);
        const IrOptimizationStats optimization = optimizeIr(ir);
        (void)optimization;
        verifyIr(ir);
        const auto returnValue = ir.foldedReturn;
#ifdef XZUFF_CHECKER_MODE
        if (json) {
            std::cout << "{\"ok\":true,\"file\":\"" << jsonEscape(inputPath)
                      << "\",\"return_value\":" << returnValue << ",\"diagnostics\":[]}\n";
        } else {
            std::cout << "Volt Lang check: PASS (" << inputPath << ", return " << returnValue << ")\n";
        }
        return 0;
#else
        if (checkOnly) {
            std::cout << "Volt Compiler check: PASS (" << inputPath << ", return " << returnValue << ")\n";
            return 0;
        }
        dispatchPlugins(volt::plugin::Event::BeforeCodeGeneration);
        const auto code = generateRv64(ir);
        dispatchPlugins(volt::plugin::Event::AfterCodeGeneration);
        const auto executable = makeGravityXexe(code);
        std::ofstream output(outputPath, std::ios::binary);
        if (!output) throw std::runtime_error("cannot create output file");
        output.write(reinterpret_cast<const char*>(executable.data()), static_cast<std::streamsize>(executable.size()));
        if (!output) throw std::runtime_error("failed while writing output file");
        std::cout << "Generated Gravity Kernel .exl executable (" << executable.size()
                  << " bytes) for target " << target << ". Entry function exits with status "
                  << returnValue << ".\n";
        std::cout << "Target ABI is Gravity Kernel RV64 ABI v1 (Exit syscall ID 0).\n";
        return 0;
#endif
    } catch (const ParserDiagnostic& diagnostic) {
#ifdef XZUFF_CHECKER_MODE
        if (json) {
            std::cout << "{\"ok\":false,\"file\":\"" << jsonEscape(inputPath)
                      << "\",\"diagnostics\":[{\"code\":\"" << diagnostic.code
                      << "\",\"message\":\"" << jsonEscape(diagnostic.what())
                      << "\",\"line\":" << diagnostic.line
                      << ",\"column\":" << diagnostic.column << "}]}\n";
        } else {
            std::cerr << "Volt Lang check: FAIL (" << inputPath << "): "
                      << diagnostic.code << ": " << diagnostic.what()
                      << " at line " << diagnostic.line << ", column " << diagnostic.column << '\n';
        }
#else
        std::cerr << "Volt Compiler error: " << diagnostic.code << ": " << diagnostic.what()
                  << " at line " << diagnostic.line << ", column " << diagnostic.column << '\n';
#endif
        return 1;
    } catch (const std::exception& error) {
#ifdef XZUFF_CHECKER_MODE
        if (json) {
            std::cout << "{\"ok\":false,\"file\":\"" << jsonEscape(inputPath)
                      << "\",\"diagnostics\":[{\"message\":\"" << jsonEscape(error.what()) << "\"}]}\n";
        } else {
            std::cerr << "Volt Lang check: FAIL (" << inputPath << "): " << error.what() << '\n';
        }
#else
        std::cerr << "Volt Compiler error: " << error.what() << '\n';
#endif
        return 1;
    }
}
