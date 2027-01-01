#include "rv64_cfg_codegen.hpp"
#include "../ir/cfg_lowering.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <iostream>
#include <limits>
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
        while count < 8 and count != 7 {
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

void testAllScalarComparisonMachineOps() {
    auto parsed = parse(R"(@main {
        variable value: i32 = 1;
        if value != 0 { value = value + 1; }
        if value <= 2 { value = value + 1; }
        if value >= 1 { value = value + 1; }
        value = value % 3;
        return value;
    })");
    require(parsed.valid(), "comparison backend source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "all scalar comparisons must emit RV64IM");
    bool hasXor = false, hasSltu = false, hasSlt = false, hasXori = false, hasRemw = false;
    for (const auto word : emitted.instructions) {
        const auto opcode = word & 0x7FU;
        const auto funct3 = (word >> 12U) & 0x7U;
        hasXor |= opcode == 0x33U && funct3 == 4U;
        hasSltu |= opcode == 0x33U && funct3 == 3U;
        hasSlt |= opcode == 0x33U && funct3 == 2U;
        hasXori |= opcode == 0x13U && funct3 == 4U;
        hasRemw |= opcode == 0x3BU && funct3 == 6U && ((word >> 25U) & 0x7FU) == 1U;
    }
    require(hasXor && hasSltu, "not-equal must emit XOR and SLTU");
    require(hasSlt && hasXori, "less-equal must emit reversed SLT and XORI");
    require(hasRemw, "remainder must emit RV64 REMW");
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

void testSignedI32ImmediateMaterialization() {
    for (const std::int32_t literal : {
             std::numeric_limits<std::int32_t>::min(),
             std::numeric_limits<std::int32_t>::max()}) {
        volt::ir::cfg::Builder builder("signed_immediate");
        (void)builder.createBlock();
        const auto value = builder.constant(volt::ir::Type::I32, literal);
        builder.returnValue(volt::ir::Type::I32, value);
        const auto emitted = volt::backend::rv64::emitCfg(builder.finish());
        require(emitted.valid(), "signed i32 boundary constants must emit");
        bool hasLui = false;
        bool hasAddiw = false;
        for (const auto word : emitted.instructions) {
            hasLui |= (word & 0x7FU) == 0x37U;
            hasAddiw |= (word & 0x7FU) == 0x1BU;
        }
        require(hasLui && hasAddiw, "large signed i32 constants must use LUI plus ADDIW");
    }
}

void testMinimumSignedI32Codegen() {
    auto parsed = parse("@main { return -2147483648; }");
    require(parsed.valid(), "minimum signed i32 backend source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "minimum signed i32 must emit RV64IM");
    require(emitted.instructions.size() >= 5, "minimum signed i32 must be materialized before exit");
}

void testRejectsI1Arithmetic() {
    volt::ir::cfg::Builder builder("invalid_i1_arithmetic");
    (void)builder.createBlock();
    const auto left = builder.constant(volt::ir::Type::I1, 1);
    const auto right = builder.constant(volt::ir::Type::I1, 0);
    const auto sum = builder.binary(volt::ir::cfg::Op::Add, volt::ir::Type::I1, left, right);
    builder.returnValue(volt::ir::Type::I32, builder.constant(volt::ir::Type::I32, 0));
    (void)sum;
    const auto emitted = volt::backend::rv64::emitCfg(builder.finish());
    require(!emitted.valid(), "i1 arithmetic must be rejected rather than miscompiled");
}
} // namespace

int main() {
    try {
        testIfElseAndPhiCodegen();
        testLoopAndLoopControlCodegen();
        testAllScalarComparisonMachineOps();
        testRejectsUnsupportedTypeAndMalformedCfg();
        testSignedI32ImmediateMaterialization();
        testMinimumSignedI32Codegen();
        testRejectsI1Arithmetic();
    } catch (const std::exception& error) {
        std::cerr << "Volt RV64 CFG codegen tests failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt RV64 CFG codegen tests: PASS\n";
    return 0;
}
