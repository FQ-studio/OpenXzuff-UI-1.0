#include "cfg_lowering.hpp"
#include "../frontend/parser.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {
volt::frontend::ParseResult parse(const std::string& source) {
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    return parser.parse();
}
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
}
int main() {
    try {
        auto parsed = parse("@main { if 1 < 2 { return 10; } else { return 20; } }");
        require(parsed.valid(), "if/else fixture must parse");
        const auto function = volt::ir::cfg::lowerIfElseAst(parsed.program);
        require(volt::ir::cfg::verify(function).valid(), "lowered CFG must verify");
        const auto text = volt::ir::cfg::format(function);
        require(text.find("cond_branch") != std::string::npos, "CFG must contain conditional branch");
        require(text.find("icmp.lt") != std::string::npos, "CFG must contain less-than comparison");
        require(text.find("return i32") != std::string::npos, "both arms must return i32");

        auto equality = parse("@main { if 7 == 7 { return 1; } else { return 0; } }");
        require(equality.valid(), "equality fixture must parse");
        require(volt::ir::cfg::verify(volt::ir::cfg::lowerIfElseAst(equality.program)).valid(),
                "equality condition must lower and verify");

        auto invalid = parse("@main { if 1 < 2 { return 1; } }");
        require(invalid.valid(), "single-arm if fixture must parse");
        bool rejected = false;
        try { (void)volt::ir::cfg::lowerIfElseAst(invalid.program); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "if without else must be rejected by this bounded lowering API");
    } catch (const std::exception& error) {
        std::cerr << "Volt Basic CFG lowering failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt Basic CFG lowering tests: PASS\n";
    return 0;
}
