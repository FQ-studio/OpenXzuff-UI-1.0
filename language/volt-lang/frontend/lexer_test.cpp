#include "lexer.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    using volt::frontend::Lexer;
    try {
        const auto tokens = Lexer(
            "// line comment\n"
            "game Demo { /* block */ title: \"Volt\\nLang\"; "
            "value: 12.5; alias: \`RAM_MAIN\`; }"
        ).scan();

        require(tokens.size() == 17, "wrong token count");
        require(tokens[0].text == "game", "wrong first token");
        require(tokens[0].line == 2 && tokens[0].column == 1, "wrong source location");
        require(tokens[1].text == "Demo", "wrong game identifier");
        require(tokens[3].text == "title", "wrong property token");
        require(tokens[5].text == "\"Volt\nLang\"", "wrong escaped string");
        require(tokens[9].text == "12.5", "wrong decimal token");
        require(tokens[13].text == "<quoted>RAM_MAIN", "wrong quoted alias");
        require(tokens.back().text == "<end>", "missing end token");

        bool rejected = false;
        try { (void)Lexer("/* never closed").scan(); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected, "unterminated block comment was accepted");

        rejected = false;
        try { (void)Lexer("\"unterminated").scan(); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected, "unterminated string was accepted");

        std::cout << "Volt shared lexer tests: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Volt shared lexer tests: FAIL: " << error.what() << '\n';
        return 1;
    }
}
