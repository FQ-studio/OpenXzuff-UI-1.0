#include "cfg_lowering.hpp"
#include "../frontend/parser.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
volt::frontend::ParseResult parse(const std::string& source) {
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    return parser.parse();
}
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
bool rejectedByLowering(const volt::frontend::AstProgram& program) {
    try {
        (void)volt::ir::cfg::lowerIfElseAst(program);
        return false;
    } catch (const std::exception&) {
        return true;
    }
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

        auto arithmetic = parse(
            "@main { if true { return (2 + 3) * 4; } else { return -7; } }");
        require(arithmetic.valid(), "arithmetic if/else fixture must parse");
        const auto arithmeticCfg = volt::ir::cfg::lowerIfElseAst(arithmetic.program);
        require(volt::ir::cfg::verify(arithmeticCfg).valid(),
                "arithmetic return CFG must verify");
        const auto arithmeticText = volt::ir::cfg::format(arithmeticCfg);
        require(arithmeticText.find("add i32") != std::string::npos,
                "then arm must lower addition");
        require(arithmeticText.find("mul i32") != std::string::npos,
                "then arm must lower multiplication");
        require(arithmeticText.find("neg i32") != std::string::npos,
                "else arm must lower unary negation");

        auto arithmeticCondition = parse(
            "@main { if (1 + 2) == 3 { return 42; } else { return 0; } }");
        require(arithmeticCondition.valid(), "arithmetic condition fixture must parse");
        const auto conditionCfg = volt::ir::cfg::lowerIfElseAst(arithmeticCondition.program);
        require(volt::ir::cfg::verify(conditionCfg).valid(),
                "arithmetic comparison condition CFG must verify");
        const auto conditionText = volt::ir::cfg::format(conditionCfg);
        require(conditionText.find("add i32") != std::string::npos &&
                conditionText.find("icmp.eq") != std::string::npos,
                "arithmetic condition must lower its operands before comparison");

        const std::vector<std::pair<std::string, std::string>> comparisonFixtures{
            {"1 != 2", "icmp.ne"}, {"2 <= 2", "icmp.le"},
            {"3 > 2", "icmp.gt"}, {"3 >= 3", "icmp.ge"}
        };
        for (const auto& [condition, opcode] : comparisonFixtures) {
            auto fixture = parse("@main { if " + condition +
                " { return 1; } else { return 0; } }");
            require(fixture.valid(), "relational comparison fixture must parse");
            const auto lowered = volt::ir::cfg::lowerIfElseAst(fixture.program);
            require(volt::ir::cfg::verify(lowered).valid(),
                    "relational comparison CFG must verify");
            require(volt::ir::cfg::format(lowered).find(opcode) != std::string::npos,
                    "relational comparison must retain its distinct CFG opcode");
        }

        auto overflowCondition = parse(
            "@main { if (2147483647 + 1) < 3 { return 1; } else { return 0; } }");
        require(overflowCondition.valid(), "overflow condition fixture must parse");
        require(rejectedByLowering(overflowCondition.program),
                "overflow in a constant condition must be rejected");

        auto divideByZero = parse(
            "@main { if true { return 10 / (3 - 3); } else { return 0; } }");
        require(divideByZero.valid(), "division-by-zero fixture must parse");
        require(rejectedByLowering(divideByZero.program),
                "constant division by zero must be rejected before CFG emission");

        auto overflow = parse(
            "@main { if true { return 2147483647 + 1; } else { return 0; } }");
        require(overflow.valid(), "overflow fixture must parse");
        require(rejectedByLowering(overflow.program),
                "signed i32 overflow must be rejected before CFG emission");

        auto invalid = parse("@main { if 1 < 2 { return 1; } }");
        require(invalid.valid(), "single-arm if fixture must parse");
        require(rejectedByLowering(invalid.program),
                "if without else must be rejected by this bounded lowering API");
    } catch (const std::exception& error) {
        std::cerr << "Volt Basic CFG lowering failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt Basic CFG lowering tests: PASS\n";
    return 0;
}
