#include "ast_validation.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        using namespace volt::frontend;

        AstProgram valid;
        auto& root = valid.createRoot();
        auto main = std::make_unique<AstNode>(AstKind::MainDecl);
        auto block = std::make_unique<AstNode>(AstKind::BlockStmt);
        block->append(std::make_unique<AstNode>(AstKind::ReturnStmt));
        main->append(std::move(block));
        root.append(std::move(main));
        require(validateAst(valid).valid(), "valid program AST was rejected");

        AstProgram missingRoot;
        const auto missing = validateAst(missingRoot);
        require(!missing.valid() && missing.diagnostics.front().code == "VAST001",
                "missing AST root was not diagnosed");

        AstProgram invalidSpan;
        auto& badRoot = invalidSpan.createRoot({0, 0, 0, 1, 1, 1});
        badRoot.append(std::make_unique<AstNode>(AstKind::ReturnStmt));
        const auto spanResult = validateAst(invalidSpan);
        require(!spanResult.valid() && spanResult.diagnostics.front().code == "VAST004",
                "invalid source span was not diagnosed");

        AstProgram nullChild;
        nullChild.createRoot().children.push_back(nullptr);
        const auto nullResult = validateAst(nullChild);
        require(!nullResult.valid(), "null AST child was not diagnosed");
        bool foundNull = false;
        for (const auto& diagnostic : nullResult.diagnostics)
            foundNull = foundNull || diagnostic.code == "VAST005";
        require(foundNull, "null-child diagnostic code was not emitted");

        AstProgram nestedProgram;
        nestedProgram.createRoot().append(std::make_unique<AstNode>(AstKind::Program));
        const auto nestedResult = validateAst(nestedProgram);
        bool foundNested = false;
        for (const auto& diagnostic : nestedResult.diagnostics)
            foundNested = foundNested || diagnostic.code == "VAST006";
        require(foundNested, "nested Program node was not rejected");

        AstProgram deep;
        auto& deepRoot = deep.createRoot();
        auto* cursor = &deepRoot;
        for (int i = 0; i < 4; ++i) {
            auto child = std::make_unique<AstNode>(AstKind::BlockStmt);
            cursor = &cursor->append(std::move(child));
        }
        AstValidationOptions shallow;
        shallow.maximumDepth = 2;
        const auto depthResult = validateAst(deep, shallow);
        bool foundDepth = false;
        for (const auto& diagnostic : depthResult.diagnostics)
            foundDepth = foundDepth || diagnostic.code == "VAST003";
        require(foundDepth, "AST maximum-depth limit was not enforced");

        std::cout << "Volt AST validation tests: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Volt AST validation tests: FAIL: " << error.what() << '\n';
        return 1;
    }
}
