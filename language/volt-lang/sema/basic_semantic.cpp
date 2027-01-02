#include "basic_semantic.hpp"
#include "../module/module_resolver.hpp"

#include <algorithm>

#include <charconv>
#include <cstdint>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace volt::sema {
namespace {
Type builtinType(std::string_view name) {
    if (name == "void") return {TypeKind::Void};
    if (name == "bool") return {TypeKind::Bool};
    if (name == "i8") return {TypeKind::I8};
    if (name == "i16") return {TypeKind::I16};
    if (name == "i32") return {TypeKind::I32};
    if (name == "i64") return {TypeKind::I64};
    if (name == "u8") return {TypeKind::U8};
    if (name == "u16") return {TypeKind::U16};
    if (name == "u32") return {TypeKind::U32};
    if (name == "u64") return {TypeKind::U64};
    if (name == "f32") return {TypeKind::F32};
    if (name == "f64") return {TypeKind::F64};
    if (name == "string") return {TypeKind::String};
    return {};
}
bool isNumericLiteral(std::string_view value) {
    return !value.empty() && value.front() >= '0' && value.front() <= '9';
}
bool isFloatingLiteral(std::string_view value) {
    return value.find('.') != std::string_view::npos ||
           value.find('e') != std::string_view::npos ||
           value.find('E') != std::string_view::npos;
}
bool isValidFloatingLiteral(std::string_view value) {
    if (value.empty()) return false;
    double parsedValue = 0.0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(),
        parsedValue, std::chars_format::general);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() &&
           std::isfinite(parsedValue);
}
}

bool BasicSemanticResult::valid() const noexcept {
    return error_count() == 0;
}
std::size_t BasicSemanticResult::error_count() const noexcept {
    std::size_t count = 0;
    for (const auto& diagnostic : diagnostics)
        if (diagnostic.severity == Diagnostic::Severity::Error) ++count;
    return count;
}

std::vector<ImportedFunctionSignature> collectImportedFunctionInterfaces(
    const frontend::AstProgram& program, const module::Resolution& resolution) {
    std::vector<ImportedFunctionSignature> interfaces;
    if (program.root == nullptr) return interfaces;
    for (const auto& import : program.root->children) {
        if (import->kind != frontend::AstKind::ImportDecl) continue;
        const std::string moduleName = import->value;
        const std::size_t separator = moduleName.find_last_of('.');
        const std::string qualifier = import->children.empty()
            ? moduleName.substr(separator == std::string::npos ? 0 : separator + 1)
            : import->children.front()->value;
        const auto module = std::find_if(resolution.modules.begin(), resolution.modules.end(),
            [&](const auto& candidate) { return candidate.name == moduleName; });
        if (module == resolution.modules.end()) continue;
        for (const auto& function : module->functions) {
            ImportedFunctionSignature signature;
            signature.qualifier = qualifier;
            signature.name = function.name;
            signature.result = builtinType(function.result_type);
            signature.location = {module->path.generic_string(), 1, 1};
            for (const auto& parameter : function.parameter_types)
                signature.parameters.push_back(builtinType(parameter));
            interfaces.push_back(std::move(signature));
        }
    }
    return interfaces;
}

BasicSemanticResult BasicSemanticAnalyzer::analyze(
    const frontend::AstProgram& program, BasicSemanticOptions options) {
    diagnostics_ = DiagnosticBag{};
    scopes_ = ScopeStack{};
    functions_.clear();
    importedFunctions_.clear();
    for (const auto& imported : options.importedFunctions) {
        if (imported.qualifier.empty() || imported.name.empty() || !imported.result.valid()) {
            diagnostics_.error("VSEMA202", "imported function interface contains an invalid name or result type", imported.location);
            continue;
        }
        const std::string key = imported.qualifier + "." + imported.name;
        if (!importedFunctions_.emplace(key, imported).second)
            diagnostics_.error("VSEMA203", "duplicate imported function interface '" + key + "'", imported.location);
    }
    imports_.clear();
    options_ = std::move(options);
    mainCount_ = 0;
    loopDepth_ = 0;

    if (program.root == nullptr || program.root->kind != frontend::AstKind::Program) {
        diagnostics_.error("VSEMA100", "semantic analysis requires a Program AST root");
    } else {
        bool sawModule = false;
        for (const auto& child : program.root->children) {
            if (child->kind == frontend::AstKind::ModuleDecl) {
                if (sawModule) reportError("VSEMA101", "only one module declaration is allowed", *child);
                sawModule = true;
            } else if (child->kind == frontend::AstKind::ImportDecl) {
                const std::string qualifier = child->children.empty()
                    ? child->value.substr(child->value.find_last_of('.') == std::string::npos
                        ? 0 : child->value.find_last_of('.') + 1)
                    : child->children.front()->value;
                if (!imports_.insert(qualifier).second)
                    reportError("VSEMA102", "duplicate import qualifier '" + qualifier + "'", *child);
            } else if (child->kind == frontend::AstKind::FunctionDecl) {
                collectFunction(*child);
            } else if (child->kind == frontend::AstKind::MainDecl) {
                ++mainCount_;
            }
        }

        for (const auto& child : program.root->children) {
            if (child->kind == frontend::AstKind::ConstantDecl ||
                child->kind == frontend::AstKind::VariableDecl) {
                analyzeDeclaration(*child, true);
            }
        }
        for (const auto& child : program.root->children) {
            if (child->kind == frontend::AstKind::FunctionDecl) analyzeFunction(*child);
            else if (child->kind == frontend::AstKind::MainDecl) analyzeMain(*child);
        }
        if (options_.requireMain && mainCount_ != 1)
            diagnostics_.error("VSEMA103", "an executable module must declare exactly one @main entry point");
    }

    BasicSemanticResult result;
    result.diagnostics = diagnostics_.all();
    return result;
}

void BasicSemanticAnalyzer::collectFunction(const frontend::AstNode& node) {
    FunctionSignature signature;
    signature.location = location(node);
    const frontend::AstNode* returnType = nullptr;
    for (const auto& child : node.children) {
        if (child->kind == frontend::AstKind::ParameterDecl) {
            if (child->children.empty()) {
                reportError("VSEMA104", "function parameter is missing its type", *child);
                signature.parameters.push_back({});
            } else {
                signature.parameters.push_back(resolveType(*child->children.front()));
            }
        } else if (child->kind == frontend::AstKind::TypeExpr) {
            returnType = child.get();
            break;
        }
    }
    if (returnType == nullptr) {
        reportError("VSEMA105", "function is missing its result type", node);
        signature.result = {};
    } else {
        signature.result = resolveType(*returnType);
    }
    if (!signature.result.valid()) return;
    if (functions_.contains(node.value)) {
        reportError("VSEMA106", "duplicate function '" + node.value + "'", node);
        return;
    }
    functions_.emplace(node.value, signature);
    (void)scopes_.declare(Symbol{node.value, SymbolKind::Function, signature.result,
                                signature.location, false}, diagnostics_);
}

void BasicSemanticAnalyzer::analyzeFunction(const frontend::AstNode& node) {
    const auto found = functions_.find(node.value);
    if (found == functions_.end()) return;
    scopes_.push();
    std::size_t parameterIndex = 0;
    const frontend::AstNode* body = nullptr;
    for (const auto& child : node.children) {
        if (child->kind == frontend::AstKind::ParameterDecl) {
            const Type type = parameterIndex < found->second.parameters.size()
                ? found->second.parameters[parameterIndex] : Type{};
            (void)scopes_.declare(Symbol{child->value, SymbolKind::Parameter, type,
                location(*child), true}, diagnostics_);
            ++parameterIndex;
        } else if (child->kind == frontend::AstKind::BlockStmt) {
            body = child.get();
        }
    }
    if (body != nullptr) {
        analyzeBlock(*body, found->second.result);
        if (found->second.result.kind != TypeKind::Void && !alwaysReturns(*body))
            reportError("VSEMA140", "non-void function '" + node.value +
                "' does not return a value on every reachable path", *body);
    }
    scopes_.pop();
}

bool BasicSemanticAnalyzer::alwaysReturns(const frontend::AstNode& node) const noexcept {
    using frontend::AstKind;
    if (node.kind == AstKind::ReturnStmt) return true;
    if (node.kind == AstKind::BlockStmt) {
        for (const auto& child : node.children)
            if (alwaysReturns(*child)) return true;
        return false;
    }
    if (node.kind == AstKind::IfStmt && node.children.size() == 3)
        return alwaysReturns(*node.children[1]) && alwaysReturns(*node.children[2]);
    return false;
}

void BasicSemanticAnalyzer::analyzeMain(const frontend::AstNode& node) {
    scopes_.push();
    if (!node.children.empty()) analyzeBlock(*node.children.front(), {TypeKind::I32});
    scopes_.pop();
}

void BasicSemanticAnalyzer::analyzeBlock(const frontend::AstNode& node, Type returnType) {
    scopes_.push();
    for (const auto& child : node.children) analyzeStatement(*child, returnType);
    scopes_.pop();
}

void BasicSemanticAnalyzer::analyzeStatement(const frontend::AstNode& node, Type returnType) {
    using frontend::AstKind;
    switch (node.kind) {
    case AstKind::BlockStmt:
        analyzeBlock(node, returnType);
        break;
    case AstKind::ConstantDecl:
    case AstKind::VariableDecl:
        analyzeDeclaration(node, false);
        break;
    case AstKind::ReturnStmt:
        if (node.children.empty()) {
            if (returnType.kind != TypeKind::Void)
                reportError("VSEMA107", "non-void function must return a value", node);
        } else {
            const Type valueType = analyzeExpression(*node.children.front());
            if (!sameOrConvertible(valueType, returnType))
                reportError("VSEMA108", "return value type '" + std::string(typeName(valueType)) +
                    "' does not match function result type '" + std::string(typeName(returnType)) + "'", node);
        }
        break;
    case AstKind::AssignmentStmt:
        if (node.children.size() != 2) {
            reportError("VSEMA109", "malformed assignment statement", node);
            break;
        }
        if (node.children[0]->kind != AstKind::IdentifierExpr) {
            reportError("VSEMA110", "assignment target must be a variable name in this language subset", *node.children[0]);
            (void)analyzeExpression(*node.children[1]);
            break;
        } else {
            const auto* symbol = scopes_.lookup(node.children[0]->value);
            const Type valueType = analyzeExpression(*node.children[1]);
            if (symbol == nullptr) {
                reportError("VSEMA111", "unknown assignment target '" + node.children[0]->value + "'", *node.children[0]);
            } else {
                (void)isAssignable(*symbol, valueType, diagnostics_, location(node));
            }
        }
        break;
    case AstKind::BreakStmt:
        if (loopDepth_ == 0)
            reportError("VSEMA138", "'break' may only be used inside a while loop", node);
        break;
    case AstKind::ContinueStmt:
        if (loopDepth_ == 0)
            reportError("VSEMA139", "'continue' may only be used inside a while loop", node);
        break;
    case AstKind::IfStmt:
        if (node.children.size() < 2) {
            reportError("VSEMA112", "malformed control-flow statement", node);
            break;
        }
        if (analyzeExpression(*node.children.front()).kind != TypeKind::Bool)
            reportError("VSEMA113", "control-flow condition must have type bool", *node.children.front());
        analyzeStatement(*node.children[1], returnType);
        if (node.children.size() > 2) analyzeStatement(*node.children[2], returnType);
        break;
    case AstKind::WhileStmt:
        if (node.children.size() != 2) {
            reportError("VSEMA112", "malformed while statement", node);
            break;
        }
        if (analyzeExpression(*node.children.front()).kind != TypeKind::Bool)
            reportError("VSEMA113", "control-flow condition must have type bool", *node.children.front());
        ++loopDepth_;
        analyzeStatement(*node.children[1], returnType);
        --loopDepth_;
        break;
    case AstKind::ExprStmt:
        if (!node.children.empty()) (void)analyzeExpression(*node.children.front());
        break;
    default:
        reportError("VSEMA114", "statement kind '" + std::string(frontend::astKindName(node.kind)) +
            "' is not supported in this semantic pass", node);
        break;
    }
}

void BasicSemanticAnalyzer::analyzeDeclaration(const frontend::AstNode& node, bool global) {
    const bool constant = node.kind == frontend::AstKind::ConstantDecl;
    Type declaredType{};
    const frontend::AstNode* initializer = nullptr;
    if (!node.children.empty() && node.children.front()->kind == frontend::AstKind::TypeExpr) {
        declaredType = resolveType(*node.children.front());
        if (node.children.size() > 1) initializer = node.children[1].get();
    } else if (!node.children.empty()) {
        initializer = node.children.front().get();
    }
    if (initializer != nullptr) {
        const Type valueType = analyzeExpression(*initializer);
        if (!declaredType.valid()) declaredType = valueType;
        else if (!sameOrConvertible(valueType, declaredType))
            reportError("VSEMA115", "initializer type '" + std::string(typeName(valueType)) +
                "' is incompatible with declared type '" + std::string(typeName(declaredType)) + "'", node);
    }
    if (!declaredType.valid()) {
        reportError("VSEMA116", "declaration '" + node.value + "' requires a type or initializer", node);
        return;
    }
    if (constant && initializer == nullptr) {
        reportError("VSEMA117", "constant '" + node.value + "' requires an initializer", node);
        return;
    }
    (void)scopes_.declare(Symbol{node.value,
        constant ? SymbolKind::Constant : SymbolKind::Variable,
        declaredType, location(node), !constant}, diagnostics_);
    (void)global;
}

Type BasicSemanticAnalyzer::analyzeExpression(const frontend::AstNode& node) {
    using frontend::AstKind;
    switch (node.kind) {
    case AstKind::LiteralExpr:
        if (node.value == "true" || node.value == "false") return {TypeKind::Bool};
        if (!node.value.empty() && node.value.front() == '"') return {TypeKind::String};
        if (isNumericLiteral(node.value)) {
            if (isFloatingLiteral(node.value)) {
                if (!isValidFloatingLiteral(node.value)) {
                    reportError("VSEMA141", "floating-point literal is malformed or outside the finite f64 range", node);
                    return {};
                }
                return {TypeKind::F64};
            }
            std::int64_t value = 0;
            const auto* begin = node.value.data();
            const auto* end = begin + node.value.size();
            const auto parsed = std::from_chars(begin, end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                reportError("VSEMA118", "integer literal is outside the supported signed i64 range", node);
                return {};
            }
            if (value < std::numeric_limits<std::int32_t>::min() ||
                value > std::numeric_limits<std::int32_t>::max())
                return {TypeKind::I64};
            return {TypeKind::I32};
        }
        reportError("VSEMA119", "unsupported literal form", node);
        return {};
    case AstKind::IdentifierExpr: {
        const Symbol* symbol = scopes_.lookup(node.value);
        if (symbol == nullptr) {
            reportError("VSEMA120", "unknown identifier '" + node.value + "'", node);
            return {};
        }
        return symbol->type;
    }
    case AstKind::UnaryExpr: {
        if (node.children.size() != 1) {
            reportError("VSEMA121", "malformed unary expression", node);
            return {};
        }
        // The magnitude 2147483648 is valid only as the operand of unary minus,
        // where it represents the minimum signed i32 value.
        if (node.value == "-" && node.children.front()->kind == AstKind::LiteralExpr &&
            node.children.front()->value == "2147483648")
            return {TypeKind::I32};
        if (node.value == "-" && node.children.front()->kind == AstKind::LiteralExpr &&
            node.children.front()->value == "9223372036854775808")
            return {TypeKind::I64};
        const Type operand = analyzeExpression(*node.children.front());
        if (node.value == "not") {
            if (operand.kind != TypeKind::Bool)
                reportError("VSEMA122", "'not' requires a bool operand", node);
            return {TypeKind::Bool};
        }
        if (!operand.isNumeric())
            reportError("VSEMA123", "unary numeric operator requires a numeric operand", node);
        return operand;
    }
    case AstKind::BinaryExpr: {
        if (node.children.size() != 2) {
            reportError("VSEMA124", "malformed binary expression", node);
            return {};
        }
        const Type left = analyzeExpression(*node.children[0]);
        const Type right = analyzeExpression(*node.children[1]);
        if (node.value == "and" || node.value == "or") {
            if (left.kind != TypeKind::Bool || right.kind != TypeKind::Bool)
                reportError("VSEMA125", "logical operators require bool operands", node);
            return {TypeKind::Bool};
        }
        if (node.value == "==" || node.value == "!=") {
            if (left != right)
                reportError("VSEMA126", "equality operands must have the same type", node);
            return {TypeKind::Bool};
        }
        if (node.value == "<" || node.value == "<=" || node.value == ">" || node.value == ">=") {
            if (left != right || !left.isNumeric())
                reportError("VSEMA127", "ordered comparison requires matching numeric operands", node);
            return {TypeKind::Bool};
        }
        if (node.value == "+" && left.kind == TypeKind::String && right.kind == TypeKind::String)
            return {TypeKind::String};
        if (left != right || !left.isNumeric())
            reportError("VSEMA128", "arithmetic operator requires matching numeric operands", node);
        return left;
    }
    case AstKind::CallExpr: {
        if (node.children.empty()) {
            reportError("VSEMA129", "malformed function call", node);
            return {};
        }
        const auto& callee = *node.children.front();
        if (callee.kind == AstKind::IdentifierExpr) {
            const auto function = functions_.find(callee.value);
            if (function == functions_.end()) {
                reportError("VSEMA130", "unknown function '" + callee.value + "'", callee);
                for (std::size_t i = 1; i < node.children.size(); ++i)
                    (void)analyzeExpression(*node.children[i]);
                return {};
            }
            const auto& signature = function->second;
            if (node.children.size() - 1 != signature.parameters.size())
                reportError("VSEMA131", "function '" + callee.value + "' called with the wrong argument count", node);
            const std::size_t count = node.children.size() - 1 < signature.parameters.size()
                ? node.children.size() - 1 : signature.parameters.size();
            for (std::size_t i = 0; i < node.children.size() - 1; ++i) {
                const Type argument = analyzeExpression(*node.children[i + 1]);
                if (i < count && !sameOrConvertible(argument, signature.parameters[i]))
                    reportError("VSEMA132", "argument type does not match parameter " +
                        std::to_string(i + 1) + " of '" + callee.value + "'", *node.children[i + 1]);
            }
            return signature.result;
        }
        if (callee.kind == AstKind::MemberExpr && isImportedQualifier(callee)) {
            const auto* qualifier = rootIdentifier(callee);
            const std::string key = qualifier == nullptr ? std::string{} :
                qualifier->value + "." + callee.value;
            const auto imported = importedFunctions_.find(key);
            if (imported == importedFunctions_.end()) {
                for (std::size_t i = 1; i < node.children.size(); ++i)
                    (void)analyzeExpression(*node.children[i]);
                reportWarning("VSEMA201", "imported member call has no loaded interface; signature checking was skipped", node);
                return {TypeKind::Void};
            }
            const auto& signature = imported->second;
            if (node.children.size() - 1 != signature.parameters.size())
                reportError("VSEMA131", "imported function '" + key + "' called with the wrong argument count", node);
            for (std::size_t i = 1; i < node.children.size(); ++i) {
                const Type argument = analyzeExpression(*node.children[i]);
                const std::size_t parameter = i - 1;
                if (parameter < signature.parameters.size() &&
                    !sameOrConvertible(argument, signature.parameters[parameter]))
                    reportError("VSEMA132", "argument type does not match parameter " +
                        std::to_string(parameter + 1) + " of imported function '" + key + "'", *node.children[i]);
            }
            return signature.result;
        }
        reportError("VSEMA133", "call target must be a declared function or imported member", callee);
        return {};
    }
    case AstKind::MemberExpr:
        reportError("VSEMA134", "member access is not type-checked without a resolved record or module type", node);
        return {};
    case AstKind::IndexExpr:
    case AstKind::ArrayExpr:
        reportError("VSEMA135", "array expressions and indexing are not yet part of the checked Basic subset", node);
        return {};
    default:
        reportError("VSEMA136", "expression kind '" + std::string(frontend::astKindName(node.kind)) +
            "' is not supported by semantic analysis", node);
        return {};
    }
}

Type BasicSemanticAnalyzer::resolveType(const frontend::AstNode& node) {
    const Type type = builtinType(node.value);
    if (!type.valid()) reportError("VSEMA137", "unknown built-in type '" + node.value + "'", node);
    return type;
}
void BasicSemanticAnalyzer::reportError(std::string code, std::string message,
                                        const frontend::AstNode& node) {
    diagnostics_.error(std::move(code), std::move(message), location(node));
}
void BasicSemanticAnalyzer::reportWarning(std::string code, std::string message,
                                          const frontend::AstNode& node) {
    diagnostics_.warning(std::move(code), std::move(message), location(node));
}
SourceLocation BasicSemanticAnalyzer::location(const frontend::AstNode& node) const {
    return {options_.sourceFile, node.span.beginLine, node.span.beginColumn};
}
bool BasicSemanticAnalyzer::isImportedQualifier(const frontend::AstNode& node) const {
    const auto* root = rootIdentifier(node);
    return root != nullptr && imports_.contains(root->value);
}
const frontend::AstNode* BasicSemanticAnalyzer::rootIdentifier(const frontend::AstNode& node) const {
    if (node.kind == frontend::AstKind::IdentifierExpr) return &node;
    if (node.kind == frontend::AstKind::MemberExpr && !node.children.empty())
        return rootIdentifier(*node.children.front());
    return nullptr;
}
bool BasicSemanticAnalyzer::sameOrConvertible(Type from, Type to) const noexcept {
    return from == to || canImplicitlyConvert(from, to);
}

} // namespace volt::sema
