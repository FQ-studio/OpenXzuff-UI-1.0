#include "parser.hpp"
#include "ast_validation.hpp"

#include <algorithm>
#include <utility>

namespace volt::frontend {
namespace {
SourceSpan tokenSpan(const Token& token) {
    SourceSpan span{};
    span.beginLine = token.line;
    span.endLine = token.line;
    span.beginColumn = token.column;
    span.endColumn = token.column + token.text.size();
    return span;
}
}

BasicParser::BasicParser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {
    if (tokens_.empty() || tokens_.back().text != "<end>") {
        tokens_.push_back({"<end>", 1, 1});
    }
}

ParseResult BasicParser::parse() {
    ParseResult result;
    const Token start = current();
    result.program.createRoot(tokenSpan(start));
    try {
        while (!atEnd()) {
            result.program.root->append(parseTopLevel());
        }
    } catch (const std::exception& error) {
        result.diagnostics.push_back({"VPARSE001", error.what(), tokenSpan(current())});
    }
    const auto validation = validateAst(result.program);
    for (const auto& diagnostic : validation.diagnostics) {
        result.diagnostics.push_back({diagnostic.code, diagnostic.message, diagnostic.span});
    }
    return result;
}

std::unique_ptr<AstNode> BasicParser::parseTopLevel() {
    if (current().text == "module") return parseModule();
    if (current().text == "import") return parseImport();
    if (current().text == "constant" || current().text == "variable") return parseDeclaration();
    if (current().text == "function") return parseFunction();
    if (current().text == "@" && lookahead().text == "main") return parseMain();
    fail("expected module, import, declaration, function or @main");
}

std::unique_ptr<AstNode> BasicParser::parseModule() {
    const Token start = expect("module", "module declaration");
    auto node = std::make_unique<AstNode>(AstKind::ModuleDecl, tokenSpan(start), parseQualifiedName());
    expect(";", "';' after module declaration");
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseImport() {
    const Token start = expect("import", "import declaration");
    auto node = std::make_unique<AstNode>(AstKind::ImportDecl, tokenSpan(start), parseQualifiedName());
    if (match("as")) {
        if (current().text == "<end>") fail("expected import alias after 'as'");
        const Token alias = current();
        ++position_;
        node->append(std::make_unique<AstNode>(
            AstKind::IdentifierExpr, tokenSpan(alias), alias.text));
    }
    expect(";", "';' after import declaration");
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseDeclaration() {
    const Token start = current();
    const bool constant = match("constant");
    if (!constant) expect("variable", "variable declaration");
    if (current().text == "<end>") fail("expected declaration name");
    const Token name = current();
    if (name.text.empty() || name.text == "<end>") fail("expected declaration name");
    ++position_;
    auto node = std::make_unique<AstNode>(
        constant ? AstKind::ConstantDecl : AstKind::VariableDecl, tokenSpan(start), name.text);
    if (match(":")) {
        const Token typeStart = current();
        node->append(std::make_unique<AstNode>(AstKind::TypeExpr, tokenSpan(typeStart), parseTypeName()));
    }
    if (match("=")) node->append(parseExpression());
    else if (constant) fail("constant declaration requires an initializer");
    expect(";", "';' after declaration");
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseFunction() {
    const Token start = expect("function", "function declaration");
    if (current().text == "<end>") fail("expected function name");
    const std::string name = current().text;
    ++position_;
    auto node = std::make_unique<AstNode>(AstKind::FunctionDecl, tokenSpan(start), name);
    expect("(", "'(' after function name");
    if (!match(")")) {
        do {
            const Token parameterStart = current();
            if (current().text == "<end>") fail("expected parameter name");
            const std::string parameterName = current().text;
            ++position_;
            expect(":", "':' after parameter name");
            auto parameter = std::make_unique<AstNode>(AstKind::ParameterDecl,
                tokenSpan(parameterStart), parameterName);
            const Token typeStart = current();
            parameter->append(std::make_unique<AstNode>(
                AstKind::TypeExpr, tokenSpan(typeStart), parseTypeName()));
            node->append(std::move(parameter));
        } while (match(","));
        expect(")", "')' after parameters");
    }
    expect("returns", "'returns' before function result type");
    const Token returnTypeStart = current();
    node->append(std::make_unique<AstNode>(
        AstKind::TypeExpr, tokenSpan(returnTypeStart), parseTypeName()));
    node->append(parseBlock());
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseMain() {
    const Token start = expect("@", "'@main' entry point");
    expect("main", "'main' after '@'");
    auto node = std::make_unique<AstNode>(AstKind::MainDecl, tokenSpan(start), "main");
    if (current().text == "{") node->append(parseBlock());
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseBlock() {
    const Token start = expect("{", "'{' to begin block");
    auto block = std::make_unique<AstNode>(AstKind::BlockStmt, tokenSpan(start));
    while (!atEnd() && current().text != "}") block->append(parseStatement());
    expect("}", "'}' to close block");
    return block;
}

std::unique_ptr<AstNode> BasicParser::parseStatement() {
    if (current().text == "break" || current().text == "continue") {
        const Token start = current();
        const AstKind kind = start.text == "break" ? AstKind::BreakStmt : AstKind::ContinueStmt;
        ++position_;
        expect(";", "';' after loop-control statement");
        return std::make_unique<AstNode>(kind, tokenSpan(start));
    }
    if (current().text == "{") return parseBlock();
    if (current().text == "constant" || current().text == "variable") return parseDeclaration();
    if (current().text == "return") return parseReturn();
    if (current().text == "if") return parseIf();
    if (current().text == "while") return parseWhile();
    const Token start = current();
    auto expression = parseExpression();
    if (match("=")) {
        auto assignment = std::make_unique<AstNode>(AstKind::AssignmentStmt, tokenSpan(start), "=");
        assignment->append(std::move(expression));
        assignment->append(parseExpression());
        expect(";", "';' after assignment");
        return assignment;
    }
    auto statement = std::make_unique<AstNode>(AstKind::ExprStmt, tokenSpan(start));
    statement->append(std::move(expression));
    expect(";", "';' after expression statement");
    return statement;
}

std::unique_ptr<AstNode> BasicParser::parseReturn() {
    const Token start = expect("return", "return statement");
    auto node = std::make_unique<AstNode>(AstKind::ReturnStmt, tokenSpan(start));
    if (current().text != ";") node->append(parseExpression());
    expect(";", "';' after return statement");
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseIf() {
    const Token start = expect("if", "if statement");
    auto node = std::make_unique<AstNode>(AstKind::IfStmt, tokenSpan(start));
    node->append(parseExpression());
    node->append(parseBlock());
    if (match("else")) {
        if (current().text == "if") node->append(parseIf());
        else node->append(parseBlock());
    }
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseWhile() {
    const Token start = expect("while", "while statement");
    auto node = std::make_unique<AstNode>(AstKind::WhileStmt, tokenSpan(start));
    node->append(parseExpression());
    node->append(parseBlock());
    return node;
}

std::unique_ptr<AstNode> BasicParser::parseExpression(int minimumPrecedence) {
    auto left = parseUnary();
    while (!atEnd()) {
        std::string op;
        const int precedence = binaryPrecedence(op);
        if (precedence < minimumPrecedence) break;
        const Token operatorToken = current();
        position_ += (lookahead().text == "=" &&
            (current().text == "=" || current().text == "!" ||
             current().text == "<" || current().text == ">")) ? 2U : 1U;
        auto right = parseExpression(precedence + 1);
        auto binary = std::make_unique<AstNode>(AstKind::BinaryExpr,
            tokenSpan(operatorToken), op);
        binary->append(std::move(left));
        binary->append(std::move(right));
        left = std::move(binary);
    }
    return left;
}

std::unique_ptr<AstNode> BasicParser::parseUnary() {
    if (current().text == "+" || current().text == "-" || current().text == "not") {
        const Token op = current();
        ++position_;
        auto node = std::make_unique<AstNode>(AstKind::UnaryExpr, tokenSpan(op), op.text);
        node->append(parseUnary());
        return node;
    }
    return parsePostfix();
}

std::unique_ptr<AstNode> BasicParser::parsePostfix() {
    auto expression = parsePrimary();
    while (!atEnd()) {
        if (match("(")) {
            const Token start = tokens_[position_ - 1];
            auto call = std::make_unique<AstNode>(AstKind::CallExpr, tokenSpan(start));
            call->append(std::move(expression));
            if (!match(")")) {
                do { call->append(parseExpression()); } while (match(","));
                expect(")", "')' after call arguments");
            }
            expression = std::move(call);
        } else if (match(".")) {
            const Token member = current();
            if (member.text == "<end>") fail("expected member name after '.'");
            ++position_;
            auto access = std::make_unique<AstNode>(AstKind::MemberExpr, tokenSpan(member), member.text);
            access->append(std::move(expression));
            expression = std::move(access);
        } else if (match("[")) {
            const Token start = tokens_[position_ - 1];
            auto index = std::make_unique<AstNode>(AstKind::IndexExpr, tokenSpan(start));
            index->append(std::move(expression));
            index->append(parseExpression());
            expect("]", "']' after index expression");
            expression = std::move(index);
        } else {
            break;
        }
    }
    return expression;
}

std::unique_ptr<AstNode> BasicParser::parsePrimary() {
    const Token token = current();
    if (token.text == "(") {
        ++position_;
        auto expression = parseExpression();
        expect(")", "')' after expression");
        return expression;
    }
    if (token.text == "[") {
        ++position_;
        auto array = std::make_unique<AstNode>(AstKind::ArrayExpr, tokenSpan(token));
        if (!match("]")) {
            do { array->append(parseExpression()); } while (match(","));
            expect("]", "']' after array elements");
        }
        return array;
    }
    if (token.text == "<end>" || token.text == ")" || token.text == "}" ||
        token.text == ";" || token.text == ",") fail("expected expression");
    ++position_;
    if (token.text == "true" || token.text == "false" ||
        (!token.text.empty() && token.text.front() == '"') ||
        (!token.text.empty() && token.text.front() >= '0' && token.text.front() <= '9')) {
        return std::make_unique<AstNode>(AstKind::LiteralExpr, tokenSpan(token), token.text);
    }
    return std::make_unique<AstNode>(AstKind::IdentifierExpr, tokenSpan(token), token.text);
}

std::string BasicParser::parseQualifiedName() {
    if (current().text == "<end>") fail("expected qualified name");
    std::string name = current().text;
    ++position_;
    while (match(".")) {
        if (current().text == "<end>") fail("expected name segment after '.'");
        name += "." + current().text;
        ++position_;
    }
    return name;
}

std::string BasicParser::parseTypeName() {
    if (current().text == "<end>") fail("expected type name");
    return parseQualifiedName();
}

const Token& BasicParser::current() const {
    return tokens_[std::min(position_, tokens_.size() - 1)];
}
const Token& BasicParser::lookahead(std::size_t offset) const {
    return tokens_[std::min(position_ + offset, tokens_.size() - 1)];
}
bool BasicParser::match(std::string_view text) {
    if (current().text != text) return false;
    ++position_;
    return true;
}
const Token& BasicParser::expect(std::string_view text, std::string_view expectation) {
    if (current().text != text) fail("expected " + std::string(expectation) +
        ", found '" + current().text + "'");
    return tokens_[position_++];
}
[[noreturn]] void BasicParser::fail(std::string message) const {
    const Token& token = current();
    throw std::runtime_error(std::move(message) + " at line " +
        std::to_string(token.line) + ", column " + std::to_string(token.column));
}
int BasicParser::binaryPrecedence(std::string& op) const {
    const std::string& token = current().text;
    if (token == "or") { op = "or"; return 1; }
    if (token == "and") { op = "and"; return 2; }
    if ((token == "=" && lookahead().text == "=") ||
        (token == "!" && lookahead().text == "=")) {
        op = token + "="; return 3;
    }
    if ((token == "<" || token == ">") && lookahead().text == "=") {
        op = token + "="; return 4;
    }
    if (token == "<" || token == ">") { op = token; return 4; }
    if (token == "+" || token == "-") { op = token; return 5; }
    if (token == "*" || token == "/" || token == "%") { op = token; return 6; }
    return 0;
}
bool BasicParser::atEnd() const noexcept { return current().text == "<end>"; }

} // namespace volt::frontend
