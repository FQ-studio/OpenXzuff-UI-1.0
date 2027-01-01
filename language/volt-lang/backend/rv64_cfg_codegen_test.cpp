#include "rv64_cfg_codegen.hpp"
#include "../ir/cfg_lowering.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

volt::frontend::ParseResult parse(const std::string& source) {
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    return parser.parse();
}

void testIfElseAndPhiCodegen() {
    auto parsed = parse(R"(@main {
        variable value: i32 = 0;
        if 4 < 9 {
            value = 41;
        } else {
            value = 42;
        }
        return value;
    })");
    require(parsed.valid(), "branch source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "branch CFG must emit RV64IM");
    require(emitted.stackFrameBytes >= 16, "SSA values and phi copies must have stack storage");
    require(!emitted.instructions.empty(), "branch codegen must emit machine words");
    bool hasConditionalBranch = false;
    bool hasJump = false;
    bool hasStore = false;
    for (const auto word : emitted.instructions) {
        hasConditionalBranch |= (word & 0x7FU) == 0x63U;
        hasJump |= (word & 0x7FU) == 0x6FU;
        hasStore |= (word & 0x7FU) == 0x23U;
    }
    require(hasConditionalBranch, "if/else must emit a conditional branch instruction");
    require(hasJump, "if/else must emit control-flow jumps");
    require(hasStore, "SSA values and phi edge copies must be stored");
}

void testLoopAndLoopControlCodegen() {
    auto parsed = parse(R"(@main {
        variable count: i32 = 0;
        while count < 8 {
            count = count + 1;
            if count == 4 { break; } else { continue; }
        }
        return count;
    })");
    require(parsed.valid(), "loop source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "loop CFG must emit RV64IM");
    require(emitted.instructions.size() > 20, "loop CFG must emit arithmetic, branches and edge copies");
}

void testRejectsUnsupportedTypeAndMalformedCfg() {
    volt::ir::cfg::Builder builder("bad_type");
    const auto entry = builder.createBlock();
    (void)entry;
    const auto value = builder.constant(volt::ir::Type::I64, 7);
    builder.returnValue(volt::ir::Type::I64, value);
    const auto result = volt::backend::rv64::emitCfg(builder.finish());
    require(!result.valid(), "unsupported i64 codegen must fail explicitly");
    require(!result.diagnostics.empty(), "unsupported type must include a diagnostic");
}
} // namespace

int main() {
    try {
        testIfElseAndPhiCodegen();
        testLoopAndLoopControlCodegen();
        testRejectsUnsupportedTypeAndMalformedCfg();
    } catch (const std::exception& error) {
        std::cerr << "Volt RV64 CFG codegen tests failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt RV64 CFG codegen tests: PASS\n";
    return 0;
}
