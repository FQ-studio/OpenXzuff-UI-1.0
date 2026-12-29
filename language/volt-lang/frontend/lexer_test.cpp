#include "lexer.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>
#include <string>

int main() {
    using volt::frontend::Lexer;

    const auto tokens = Lexer(
        "// line comment\n"
        "game Demo { /* block */ title: \"Volt\\nLang\"; "
        "value: 12.5; alias: `RAM_MAIN`; }"
    ).scan();

    assert(tokens.size() == 17);
    assert(tokens[0].text == "game");
    assert(tokens[0].line == 2 && tokens[0].column == 1);
    assert(tokens[1].text == "Demo");
    assert(tokens[3].text == "title");
        assert(tokens[5].text == "\"Volt\\nLang\"");
    assert(tokens[9].text == "12.5");
    assert(tokens[13].text == "<quoted>RAM_MAIN");
    assert(tokens.back().text == "<end>");

    bool rejected = false;
    try {
        (void)Lexer("/* never closed").scan();
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    rejected = false;
    try {
        (void)Lexer("\"unterminated").scan();
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    std::cout << "Volt shared lexer tests: PASS\n";
    return 0;
}
