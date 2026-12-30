#pragma once

#include "ast.hpp"
#include "lexer.hpp"

#include <string>
#include <vector>

namespace volt::frontend {

struct ParserDiagnostic {
    std::string code;
    std::string message;
    SourceSpan span{};
};

struct ParseResult {
    AstProgram program;
    std::vector<ParserDiagnostic> diagnostics;
    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty() && program.root != nullptr; }
};

class BasicParser final {
public:
    explicit BasicParser(std::vector<Token> tokens);
    [[nodiscard]] ParseResult parse();

private:
    [[nodiscard]] std::unique_ptr<AstNode> parseTopLevel();
    [[nodiscard]] std::unique_ptr<AstNode> parseModule();
    [[nodiscard]] std::unique_ptr<AstNode> parseImport();
    [[nodiscard]] std::unique_ptr<AstNode> parseDeclaration();
    [[nodiscard]] std::unique_ptr<AstNode> parseFunction();
    [[nodiscard]] std::unique_ptr<AstNode> parseMain();
    [[nodiscard]] std::unique_ptr<AstNode> parseBlock();
    [[nodiscard]] std::unique_ptr<AstNode> parseStatement();
    [[nodiscard]] std::unique_ptr<AstNode> parseReturn();
    [[nodiscard]] std::unique_ptr<AstNode> parseIf();
    [[nodiscard]] std::unique_ptr<AstNode> parseWhile();
    [[nodiscard]] std::unique_ptr<AstNode> parseExpression(int minimumPrecedence = 1);
    [[nodiscard]] std::unique_ptr<AstNode> parseUnary();
    [[nodiscard]] std::unique_ptr<AstNode> parsePostfix();
    [[nodiscard]] std::unique_ptr<AstNode> parsePrimary();
    [[nodiscard]] std::string parseQualifiedName();
    [[nodiscard]] std::string parseTypeName();
    [[nodiscard]] SourceSpan spanFrom(const Token& start) const;
    [[nodiscard]] const Token& current() const;
    [[nodiscard]] const Token& lookahead(std::size_t offset = 1) const;
    bool match(std::string_view text);
    const Token& expect(std::string_view text, std::string_view expectation);
    [[noreturn]] void fail(std::string message) const;
    [[nodiscard]] int binaryPrecedence(std::string& op) const;
    bool atEnd() const noexcept;

    std::vector<Token> tokens_;
    std::size_t position_ = 0;
};

} // namespace volt::frontend
