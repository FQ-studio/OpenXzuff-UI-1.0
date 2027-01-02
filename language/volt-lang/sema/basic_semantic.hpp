#pragma once

#include "../frontend/ast.hpp"
#include "semantic.hpp"

#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace volt::module { struct Resolution; }

namespace volt::sema {

struct ImportedFunctionSignature {
    std::string qualifier;
    std::string name;
    std::vector<Type> parameters;
    Type result;
    SourceLocation location;
};

[[nodiscard]] std::vector<ImportedFunctionSignature> collectImportedFunctionInterfaces(
    const frontend::AstProgram& program, const module::Resolution& resolution);

struct BasicSemanticOptions {
    bool requireMain = true;
    std::string sourceFile;
    std::vector<ImportedFunctionSignature> importedFunctions;

    BasicSemanticOptions() = default;
    BasicSemanticOptions(bool requireMainValue, std::string sourceFileValue)
        : requireMain(requireMainValue), sourceFile(std::move(sourceFileValue)) {}
};

struct BasicSemanticResult {
    std::vector<Diagnostic> diagnostics;
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] std::size_t error_count() const noexcept;
};

class BasicSemanticAnalyzer final {
public:
    [[nodiscard]] BasicSemanticResult analyze(
        const frontend::AstProgram& program,
        BasicSemanticOptions options = {});

private:
    struct FunctionSignature {
        std::vector<Type> parameters;
        Type result;
        SourceLocation location;
    };

    [[nodiscard]] Type resolveType(const frontend::AstNode& node);
    [[nodiscard]] Type analyzeExpression(const frontend::AstNode& node);
    void analyzeStatement(const frontend::AstNode& node, Type returnType);
    void analyzeBlock(const frontend::AstNode& node, Type returnType);
    void analyzeDeclaration(const frontend::AstNode& node, bool global);
    void collectFunction(const frontend::AstNode& node);
    void analyzeFunction(const frontend::AstNode& node);
    void analyzeMain(const frontend::AstNode& node);
    [[nodiscard]] bool alwaysReturns(const frontend::AstNode& node) const noexcept;
    void reportError(std::string code, std::string message,
                     const frontend::AstNode& node);
    void reportWarning(std::string code, std::string message,
                       const frontend::AstNode& node);
    [[nodiscard]] SourceLocation location(const frontend::AstNode& node) const;
    [[nodiscard]] bool isImportedQualifier(const frontend::AstNode& node) const;
    [[nodiscard]] const frontend::AstNode* rootIdentifier(const frontend::AstNode& node) const;
    [[nodiscard]] bool sameOrConvertible(Type from, Type to) const noexcept;

    DiagnosticBag diagnostics_;
    ScopeStack scopes_;
    std::unordered_map<std::string, FunctionSignature> functions_;
    std::unordered_map<std::string, ImportedFunctionSignature> importedFunctions_;
    std::unordered_set<std::string> imports_;
    BasicSemanticOptions options_;
    std::size_t mainCount_ = 0;
    std::size_t loopDepth_ = 0;
};

} // namespace volt::sema
