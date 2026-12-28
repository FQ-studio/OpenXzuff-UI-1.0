#include <cctype>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {
struct Token {
    std::string text;
    std::size_t line;
    std::size_t column;
};

class Lexer {
public:
    explicit Lexer(std::string source) : source_(std::move(source)) {}

    std::vector<Token> scan() {
        std::vector<Token> out;
        while (position_ < source_.size()) {
            char c = source_[position_];
            if (c == ' ' || c == '\t' || c == '\r') { advance(); continue; }
            if (c == '\n') { advance(); ++line_; column_ = 1; continue; }
            if (c == '/' && peek(1) == '/') {
                while (position_ < source_.size() && source_[position_] != '\n') advance();
                continue;
            }
            if (c == '/' && peek(1) == '*') {
                const auto start = line_;
                advance(); advance();
                while (position_ < source_.size() && !(source_[position_] == '*' && peek(1) == '/')) {
                    if (source_[position_] == '\n') { advance(); ++line_; column_ = 1; }
                    else advance();
                }
                if (position_ == source_.size()) fail("unterminated block comment", start, 1);
                advance(); advance();
                continue;
            }
            const auto startLine = line_;
            const auto startColumn = column_;
            if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
                std::string value;
                while (position_ < source_.size()) {
                    const char x = source_[position_];
                    if (!std::isalnum(static_cast<unsigned char>(x)) && x != '_') break;
                    value.push_back(x); advance();
                }
                out.push_back({value, startLine, startColumn});
                continue;
            }
            if (c == '"') {
                advance();
                std::string value;
                bool closed = false;
                while (position_ < source_.size()) {
                    char x = source_[position_];
                    if (x == '"') { advance(); closed = true; break; }
                    if (x == '\\') {
                        advance();
                        if (position_ == source_.size()) break;
                        const char escaped = source_[position_];
                        value.push_back(escaped == 'n' ? '\n' : escaped == 't' ? '\t' : escaped);
                        advance();
                    } else {
                        if (x == '\n') fail("newline inside string literal", line_, column_);
                        value.push_back(x); advance();
                    }
                }
                if (!closed) fail("unterminated string literal", startLine, startColumn);
                out.push_back({"\"" + value + "\"", startLine, startColumn});
                continue;
            }
            if (std::isdigit(static_cast<unsigned char>(c)) ||
                (c == '-' && std::isdigit(static_cast<unsigned char>(peek(1))))) {
                std::string value;
                if (c == '-') { value.push_back(c); advance(); }
                while (position_ < source_.size()) {
                    const char x = source_[position_];
                    if (!std::isalnum(static_cast<unsigned char>(x)) && x != '.' && x != '_') break;
                    value.push_back(x); advance();
                }
                out.push_back({value, startLine, startColumn});
                continue;
            }
            if (std::string_view("{}():;,.[]+-*/=!<>?&|%^@").find(c) != std::string_view::npos) {
                out.push_back({std::string(1, c), startLine, startColumn});
                advance();
                continue;
            }
            fail(std::string("unexpected character '") + c + "'", line_, column_);
        }
        out.push_back({"<end>", line_, column_});
        return out;
    }

private:
    char peek(std::size_t n) const { return position_ + n < source_.size() ? source_[position_ + n] : '\0'; }
    void advance() { ++position_; ++column_; }
    [[noreturn]] static void fail(const std::string& message, std::size_t line, std::size_t column) {
        throw std::runtime_error(message + " at line " + std::to_string(line) +
                                 ", column " + std::to_string(column));
    }
    std::string source_;
    std::size_t position_ = 0, line_ = 1, column_ = 1;
};

class GameParser {
public:
    explicit GameParser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    void parse() {
        while (!is("<end>")) {
            if (take("module") || take("import")) { skipToSemicolon(); continue; }
            if (take("game")) { parseGame(); continue; }
            if (take("scene")) { parseScene(); continue; }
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
    }

    const std::string& gameName() const { return gameName_; }
    const std::string& mode() const { return mode_; }
    std::size_t sceneCount() const { return sceneCount_; }
    std::size_t nodeCount() const { return nodeCount_; }

private:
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
    void parseGame() {
        if (++gameCount_ > 1) fail("only one top-level game declaration is allowed");
        gameName_ = identifier("game name");
        expect("{");
        while (!take("}")) {
            if (is("<end>")) fail("unterminated game declaration");
            const std::string key = identifier("game property");
            expect(":");
            if (key == "mode") {
                if (!mode_.empty()) fail("duplicate game mode");
                mode_ = parseMode(); expect(";");
            } else if (key == "title") {
                if (!takeString()) fail("title must be a string literal");
                expect(";");
            } else if (key == "startScene") {
                if (!startScene_.empty()) fail("duplicate startScene");
                startScene_ = takeStringValue(); expect(";");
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
    void parseScene() {
        const std::string name = identifier("scene name");
        if (!scenes_.insert(name).second) fail("duplicate scene '" + name + "'");
        ++sceneCount_;
        expect("{");
        std::unordered_set<std::string> siblings;
        while (!take("}")) {
            if (is("<end>")) fail("unterminated scene '" + name + "'");
            if (take("node")) { parseNode(siblings, 0); continue; }
            fail("scene body accepts node declarations; found '" + current().text + "'");
        }
    }
    void parseNode(std::unordered_set<std::string>& siblings, int depth) {
        if (depth > 128) fail("node nesting exceeds 128 levels");
        const std::string name = identifier("node name");
        if (!siblings.insert(name).second) fail("duplicate sibling node '" + name + "'");
        expect(":");
        const std::string type = identifier("node type");
        validateNodeMode(type);
        ++nodeCount_;
        expect("{");
        std::unordered_set<std::string> children;
        while (!take("}")) {
            if (is("<end>")) fail("unterminated node '" + name + "'");
            if (take("node")) { parseNode(children, depth + 1); continue; }
            const std::string property = identifier("node property");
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
