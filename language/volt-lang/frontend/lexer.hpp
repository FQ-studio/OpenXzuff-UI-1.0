#pragma once

#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace volt::frontend {

struct Token {
    std::string text;
    std::size_t line = 1;
    std::size_t column = 1;
};

// Shared source lexer used by Volt language frontends. It intentionally emits
// punctuation as individual tokens; grammar and meaning belong to each parser.
class Lexer {
public:
    explicit Lexer(std::string source) : source_(std::move(source)) {}

    std::vector<Token> scan() {
        std::vector<Token> tokens;
        while (position_ < source_.size()) {
            const char c = source_[position_];
            if (c == ' ' || c == '\t' || c == '\r') { advance(); continue; }
            if (c == '\n') { advance(); ++line_; column_ = 1; continue; }
            if (c == '/' && peek(1) == '/') {
                while (position_ < source_.size() && source_[position_] != '\n') advance();
                continue;
            }
            if (c == '/' && peek(1) == '*') {
                const auto startLine = line_;
                const auto startColumn = column_;
                advance(); advance();
                while (position_ < source_.size() && !(source_[position_] == '*' && peek(1) == '/')) {
                    if (source_[position_] == '\n') { advance(); ++line_; column_ = 1; }
                    else advance();
                }
                if (position_ == source_.size()) fail("unterminated block comment", startLine, startColumn);
                advance(); advance();
                continue;
            }

            const auto startLine = line_;
            const auto startColumn = column_;
            if (c == '`') {
                advance();
                std::string value;
                while (position_ < source_.size() && source_[position_] != '`' && source_[position_] != '\n') {
                    value.push_back(source_[position_]);
                    advance();
                }
                if (position_ >= source_.size() || source_[position_] != '`' || value.empty())
                    fail("unterminated or empty backtick alias", startLine, startColumn);
                advance();
                tokens.push_back({"<quoted>" + value, startLine, startColumn});
                continue;
            }
            if (isAlpha(c) || c == '_') {
                std::string value;
                while (position_ < source_.size() &&
                       (isAlpha(source_[position_]) || isDigit(source_[position_]) || source_[position_] == '_')) {
                    value.push_back(source_[position_]);
                    advance();
                }
                tokens.push_back({std::move(value), startLine, startColumn});
                continue;
            }
            if (c == '"') {
                advance();
                std::string value;
                bool closed = false;
                while (position_ < source_.size()) {
                    const char x = source_[position_];
                    if (x == '"') { advance(); closed = true; break; }
                    if (x == '\\') {
                        advance();
                        if (position_ == source_.size()) break;
                        const char escaped = source_[position_];
                        value.push_back(escaped == 'n' ? '\n' : escaped == 't' ? '\t' : escaped);
                        advance();
                    } else {
                        if (x == '\n') fail("newline inside string literal", line_, column_);
                        value.push_back(x);
                        advance();
                    }
                }
                if (!closed) fail("unterminated string literal", startLine, startColumn);
                tokens.push_back({"\"" + value + "\"", startLine, startColumn});
                continue;
            }
            if (c == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
                std::string value;
                value.push_back(c); advance();
                value.push_back(source_[position_]); advance();
                const auto digitsStart = position_;
                while (position_ < source_.size() && isHex(source_[position_])) {
                    value.push_back(source_[position_]); advance();
                }
                if (position_ == digitsStart) fail("hex address requires digits", startLine, startColumn);
                tokens.push_back({std::move(value), startLine, startColumn});
                continue;
            }
            if (isDigit(c)) {
                std::string value;
                while (position_ < source_.size()) {
                    const char x = source_[position_];
                    if (!isAlpha(x) && !isDigit(x) && x != '.' && x != '_') break;
                    value.push_back(x);
                    advance();
                }
                tokens.push_back({std::move(value), startLine, startColumn});
                continue;
            }
            if (std::string_view("@(){}:;=+-*/.,[]!<>?&|%^").find(c) != std::string_view::npos) {
                tokens.push_back({std::string(1, c), startLine, startColumn});
                advance();
                continue;
            }
            fail(std::string("unexpected character '") + c + "'", line_, column_);
        }
        tokens.push_back({"<end>", line_, column_});
        return tokens;
    }

private:
    static bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
    static bool isDigit(char c) { return c >= '0' && c <= '9'; }
    static bool isHex(char c) {
        return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }
    char peek(std::size_t offset) const {
        return position_ + offset < source_.size() ? source_[position_ + offset] : '\0';
    }
    void advance() { ++position_; ++column_; }
    [[noreturn]] static void fail(const std::string& message, std::size_t line, std::size_t column) {
        throw std::runtime_error(message + " at line " + std::to_string(line) +
                                 ", column " + std::to_string(column));
    }

    std::string source_;
    std::size_t position_ = 0;
    std::size_t line_ = 1;
    std::size_t column_ = 1;
};

} // namespace volt::frontend
