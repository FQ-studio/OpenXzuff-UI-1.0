#include <cctype>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>
#include "../frontend/lexer.hpp"
#include "../frontend/ast.hpp"
#include "../frontend/ast_validation.hpp"

namespace {
using Token = volt::frontend::Token;
using Lexer = volt::frontend::Lexer;

class GameParser {
public:
    explicit GameParser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    void parse() {
        auto& root = ast_.createRoot();
        while (!is("<end>")) {
            if (take("module") || take("import")) {
                root.append(std::make_unique<volt::frontend::AstNode>(
                    volt::frontend::AstKind::ImportDecl, sourceSpan(current()), "import"));
                skipToSemicolon();
                continue;
            }
            if (take("game")) { parseGame(root); continue; }
            if (take("scene")) { parseScene(root); continue; }
            if (take("script") || take("input") || take("component") ||
                take("animation") || take("audio") || take("material")) {
                parseNamedBlock();
                continue;
            }
            fail("unexpected top-level declaration '" + current().text + "'");
        }
        if (gameCount_ != 1) fail("a Game source must contain exactly one top-level game declaration");
        if (mode_.empty()) fail("game declaration is missing 'mode'");
        if (startScene_.empty()) fail("game declaration is missing 'startScene'");
        if (!scenes_.contains(startScene_)) fail("startScene '" + startScene_ + "' does not name a declared scene");
        if (sceneCount_ == 0) fail("Game source must declare at least one scene");
        const auto validation = volt::frontend::validateAst(ast_);
        if (!validation.valid()) {
            const auto& diagnostic = validation.diagnostics.front();
            throw std::runtime_error(diagnostic.code + ": " + diagnostic.message);
        }
    }

    const volt::frontend::AstProgram& ast() const { return ast_; }
    const std::string& gameName() const { return gameName_; }
    const std::string& mode() const { return mode_; }
    std::size_t sceneCount() const { return sceneCount_; }
    std::size_t nodeCount() const { return nodeCount_; }

private:
    static volt::frontend::SourceSpan sourceSpan(const Token& token) {
        return {0, 0, token.line, token.column, token.line, token.column + token.text.size()};
    }
    const Token& current() const { return tokens_.at(index_); }
    bool is(std::string_view value) const { return current().text == value; }
    bool take(std::string_view value) {
        if (!is(value)) return false;
        ++index_;
        return true;
    }
    void expect(std::string_view value) {
        if (!take(value)) fail("expected '" + std::string(value) + "', found '" + current().text + "'");
    }
    std::string identifier(const char* what) {
        const auto& t = current();
        if (t.text.empty() || !(std::isalpha(static_cast<unsigned char>(t.text[0])) || t.text[0] == '_'))
            fail(std::string("expected ") + what);
        ++index_;
        return t.text;
    }
    [[noreturn]] void fail(const std::string& message) const {
        throw std::runtime_error(message + " at line " + std::to_string(current().line) +
                                 ", column " + std::to_string(current().column));
    }
    void skipToSemicolon() {
        while (!is(";") && !is("<end>")) ++index_;
        expect(";");
    }
    void skipValue() {
        int parens = 0, brackets = 0;
        while (!is("<end>")) {
            if (parens == 0 && brackets == 0 && (is(";") || is("}"))) break;
            if (take("(")) { ++parens; continue; }
            if (take(")")) { if (--parens < 0) fail("unmatched ')'"); continue; }
            if (take("[")) { ++brackets; continue; }
            if (take("]")) { if (--brackets < 0) fail("unmatched ']'"); continue; }
            if (is("{")) { skipBalancedBlock(); continue; }
            ++index_;
        }
        if (parens != 0 || brackets != 0) fail("unterminated property value");
        if (!take(";") && !is("}")) fail("expected ';' after property");
    }
    void skipBalancedBlock() {
        expect("{");
        int depth = 1;
        while (depth > 0 && !is("<end>")) {
            if (take("{")) ++depth;
            else if (take("}")) --depth;
            else ++index_;
        }
        if (depth != 0) fail("unterminated block");
    }
    std::string parseMode() {
        expect("GameMode"); expect("."); 
        const std::string value = identifier("game mode");
        if (value != "TwoD" && value != "TwoPointFiveD" && value != "ThreeD")
            fail("unknown GameMode '" + value + "'");
        return value;
    }
    void parseGame(volt::frontend::AstNode& parent) {
        if (++gameCount_ > 1) fail("only one top-level game declaration is allowed");
        const Token declarationToken = current();
        gameName_ = identifier("game name");
        auto gameNode = std::make_unique<volt::frontend::AstNode>(
            volt::frontend::AstKind::GameDecl, sourceSpan(declarationToken), gameName_);
        auto& gameAst = parent.append(std::move(gameNode));
        expect("{");
        while (!take("}")) {
            if (is("<end>")) fail("unterminated game declaration");
            const Token propertyToken = current();
            const std::string key = identifier("game property");
            auto propertyNode = std::make_unique<volt::frontend::AstNode>(
                volt::frontend::AstKind::PropertyDecl, sourceSpan(propertyToken), key);
            auto& propertyAst = gameAst.append(std::move(propertyNode));
            expect(":");
            if (key == "mode") {
                if (!mode_.empty()) fail("duplicate game mode");
                mode_ = parseMode();
                propertyAst.value += "=" + mode_;
                expect(";");
            } else if (key == "title") {
                if (!takeString()) fail("title must be a string literal");
                propertyAst.value += "=" + tokens_[index_ - 1].text;
                expect(";");
            } else if (key == "startScene") {
                if (!startScene_.empty()) fail("duplicate startScene");
                startScene_ = takeStringValue();
                propertyAst.value += "=" + startScene_;
                expect(";");
            } else if (key == "window") {
                if (!is("GameWindow")) fail("window must use GameWindow");
                ++index_;
                skipBalancedBlock();
            } else {
                skipValue();
            }
        }
    }
    bool takeString() {
        if (current().text.size() < 2 || current().text.front() != '"' || current().text.back() != '"') return false;
        ++index_; return true;
    }
    std::string takeStringValue() {
        if (current().text.size() < 2 || current().text.front() != '"' || current().text.back() != '"')
            fail("expected a string literal");
        std::string result = current().text.substr(1, current().text.size() - 2);
        ++index_; return result;
    }
    void parseScene(volt::frontend::AstNode& parent) {
        const Token declarationToken = current();
        const std::string name = identifier("scene name");
        if (!scenes_.insert(name).second) fail("duplicate scene '" + name + "'");
        ++sceneCount_;
        auto sceneNode = std::make_unique<volt::frontend::AstNode>(
            volt::frontend::AstKind::SceneDecl, sourceSpan(declarationToken), name);
        auto& sceneAst = parent.append(std::move(sceneNode));
        expect("{");
        std::unordered_set<std::string> siblings;
        while (!take("}")) {
            if (is("<end>")) fail("unterminated scene '" + name + "'");
            if (take("node")) { parseNode(sceneAst, siblings, 0); continue; }
            fail("scene body accepts node declarations; found '" + current().text + "'");
        }
    }
    void parseNode(volt::frontend::AstNode& parent,
                   std::unordered_set<std::string>& siblings, int depth) {
        if (depth > 128) fail("node nesting exceeds 128 levels");
        const Token declarationToken = current();
        const std::string name = identifier("node name");
        if (!siblings.insert(name).second) fail("duplicate sibling node '" + name + "'");
        expect(":");
        const std::string type = identifier("node type");
        validateNodeMode(type);
        ++nodeCount_;
        auto nodeAst = std::make_unique<volt::frontend::AstNode>(
            volt::frontend::AstKind::NodeDecl, sourceSpan(declarationToken), name + ":" + type);
        auto& nodeRef = parent.append(std::move(nodeAst));
        expect("{");
        std::unordered_set<std::string> children;
        while (!take("}")) {
            if (is("<end>")) fail("unterminated node '" + name + "'");
            if (take("node")) { parseNode(nodeRef, children, depth + 1); continue; }
            const Token propertyToken = current();
            const std::string property = identifier("node property");
            auto propertyAst = std::make_unique<volt::frontend::AstNode>(
                volt::frontend::AstKind::PropertyDecl, sourceSpan(propertyToken), property);
            nodeRef.append(std::move(propertyAst));
            expect(":");
            if (is("<end>")) fail("missing value for node property '" + property + "'");
            skipValue();
        }
    }
    void validateNodeMode(const std::string& type) {
        const bool is2D = type.ends_with("2D");
        const bool is3D = type.ends_with("3D") || type == "Billboard3D";
        if (mode_ == "TwoD" && is3D)
            fail("3D node '" + type + "' is not valid in GameMode.TwoD");
        if (mode_ == "ThreeD" && is2D)
            fail("2D node '" + type + "' is not valid in GameMode.ThreeD");
    }
    void parseNamedBlock() {
        (void)identifier("declaration name");
        if (take(":")) (void)identifier("declaration type");
        if (!is("{")) fail("expected '{' after named Game declaration");
        skipBalancedBlock();
    }

    std::vector<Token> tokens_;
    volt::frontend::AstProgram ast_;
    std::size_t index_ = 0;
    int gameCount_ = 0;
    std::size_t sceneCount_ = 0, nodeCount_ = 0;
    std::string gameName_, mode_, startScene_;
    std::unordered_set<std::string> scenes_;
};
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: volt-game-check <input.xl>\n";
        return 2;
    }
    const std::string path = argv[1];
    if (path.size() < 3 || path.substr(path.size() - 3) != ".xl") {
        std::cerr << "volt-game-check: source files must use the .xl extension\n";
        return 2;
    }
    try {
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("cannot open source file");
        const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        GameParser parser(Lexer(source).scan());
        parser.parse();
        std::cout << "Volt Lang Game check: PASS\n"
                  << "  Game: " << parser.gameName() << '\n'
                  << "  Mode: " << parser.mode() << '\n'
                  << "  Scenes: " << parser.sceneCount() << '\n'
                  << "  Nodes: " << parser.nodeCount() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Volt Lang Game check: FAIL: " << error.what() << '\n';
        return 1;
    }
}
