#include "rv64_cfg_codegen.hpp"
#include "../ir/cfg_lowering.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <cstdint>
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
        if value > 0 { value = value + 1; }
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

void testI64ArithmeticAndAbiCodegen() {
    volt::ir::cfg::Builder builder("i64_arithmetic");
    (void)builder.createBlock();
    const auto left = builder.parameter(volt::ir::Type::I64, 0);
    const auto right = builder.constant(volt::ir::Type::I64, 5000000000LL);
    const auto sum = builder.binary(volt::ir::cfg::Op::Add, volt::ir::Type::I64, left, right);
    const auto doubled = builder.binary(volt::ir::cfg::Op::Multiply, volt::ir::Type::I64, sum, right);
    builder.returnValue(volt::ir::Type::I64, doubled);
    const auto result = volt::backend::rv64::emitCfg(builder.finish());
    require(result.valid(), "i64 parameters, constants, arithmetic and returns must emit RV64");
    bool hasLd = false, hasSd = false, hasAdd = false, hasMul = false;
    for (const auto word : result.instructions) {
        const auto opcode = word & 0x7FU;
        const auto funct3 = (word >> 12U) & 0x7U;
        hasLd |= opcode == 0x03U && funct3 == 3U;
        hasSd |= opcode == 0x23U && funct3 == 3U;
        hasAdd |= opcode == 0x33U && funct3 == 0U && ((word >> 25U) & 0x7FU) == 0U;
        hasMul |= opcode == 0x33U && funct3 == 0U && ((word >> 25U) & 0x7FU) == 1U;
    }
    require(hasLd && hasSd, "i64 SSA slots must use RV64 LD/SD");
    require(hasAdd && hasMul, "i64 arithmetic must use full-width RV64 ADD/MUL, not ADDW/MULW");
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
        bool decodedExpectedValue = false;
        for (std::size_t i = 0; i + 1 < emitted.instructions.size(); ++i) {
            const std::uint32_t lui = emitted.instructions[i];
            const std::uint32_t addiw = emitted.instructions[i + 1];
            if ((lui & 0x7FU) != 0x37U || (addiw & 0x7FU) != 0x1BU)
                continue;
            const std::uint32_t rd = (lui >> 7U) & 0x1FU;
            const std::uint32_t addiwRd = (addiw >> 7U) & 0x1FU;
            const std::uint32_t addiwRs1 = (addiw >> 15U) & 0x1FU;
            if (rd != addiwRd || rd != addiwRs1) continue;
            const std::uint32_t highBits = lui & 0xFFFFF000U;
            const std::int64_t high = highBits >= 0x80000000U
                ? static_cast<std::int64_t>(highBits) - 0x100000000LL
                : static_cast<std::int64_t>(highBits);
            const std::uint32_t rawLow = (addiw >> 20U) & 0xFFFU;
            const std::int64_t low = rawLow >= 0x800U
                ? static_cast<std::int64_t>(rawLow) - 0x1000LL
                : static_cast<std::int64_t>(rawLow);
            std::int64_t value = high + low;
            if (value >= 0x80000000LL) value -= 0x100000000LL;
            if (value < -0x80000000LL) value += 0x100000000LL;
            decodedExpectedValue |= value == literal;
        }
        require(decodedExpectedValue, "LUI plus ADDIW must reconstruct the exact signed i32 literal");
    }
}

void testBooleanComparisonCodegen() {
    auto parsed = parse("@main { if true == false { return 1; } if true != false { return 2; } return 0; }");
    require(parsed.valid(), "boolean comparison backend source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "boolean literal comparisons must emit RV64IM");
    bool hasXor = false, hasSltu = false;
    for (const auto word : emitted.instructions) {
        const auto opcode = word & 0x7FU;
        const auto funct3 = (word >> 12U) & 0x7U;
        hasXor |= opcode == 0x33U && funct3 == 4U;
        hasSltu |= opcode == 0x33U && funct3 == 3U;
    }
    require(hasXor && hasSltu, "boolean equality/inequality must emit XOR and SLTU");
}

void testMinimumSignedI32Codegen() {
    auto parsed = parse("@main { return -2147483648; }");
    require(parsed.valid(), "minimum signed i32 backend source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "minimum signed i32 must emit RV64IM");
    require(emitted.instructions.size() >= 5, "minimum signed i32 must be materialized before exit");
}

void testBoolValuedLogicalCodegen() {
    auto parsed = parse(R"(@main {
        variable first: bool = true;
        variable second: bool = false;
        variable combined: bool = first and not second;
        combined = combined or (first and second);
        if combined { return 1; }
        return 0;
    })");
    require(parsed.valid(), "bool-valued logical backend source must parse");
    const auto cfg = volt::ir::cfg::lowerAstToCfg(parsed.program);
    const auto emitted = volt::backend::rv64::emitCfg(cfg);
    require(emitted.valid(), "bool-valued logical CFG must emit RV64IM");
    std::size_t branchCount = 0;
    bool hasBooleanBne = false;
    for (const auto word : emitted.instructions) {
        if ((word & 0x7FU) != 0x63U) continue;
        ++branchCount;
        const auto rs1 = (word >> 15U) & 0x1FU;
        const auto rs2 = (word >> 20U) & 0x1FU;
        const auto funct3 = (word >> 12U) & 0x7U;
        hasBooleanBne |= rs1 == 5U && rs2 == 0U && funct3 == 1U;
    }
    require(branchCount >= 4, "short-circuit bool expressions must emit conditional branches");
    require(hasBooleanBne, "bool conditions must branch on nonzero values using BNE");
}

void testRejectsOversizedStackFrame() {
    volt::ir::cfg::Builder builder("oversized_stack_frame");
    (void)builder.createBlock();
    volt::ir::cfg::ValueId last = 0;
    for (std::int32_t i = 0; i < 510; ++i)
        last = builder.constant(volt::ir::Type::I32, i);
    builder.returnValue(volt::ir::Type::I32, last);
    const auto emitted = volt::backend::rv64::emitCfg(builder.finish());
    require(!emitted.valid(), "CFG stack frames above 2032 bytes must be rejected");
    require(!emitted.diagnostics.empty() &&
            emitted.diagnostics.front().find("2032-byte limit") != std::string::npos,
            "oversized stack frame must report its explicit supported limit");
    require(emitted.instructions.empty(), "failed code generation must not return partial machine code");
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
        testI64ArithmeticAndAbiCodegen();
        testSignedI32ImmediateMaterialization();
        testMinimumSignedI32Codegen();
        testBooleanComparisonCodegen();
        testBoolValuedLogicalCodegen();
        testRejectsI1Arithmetic();
        testRejectsOversizedStackFrame();
    } catch (const std::exception& error) {
        std::cerr << "Volt RV64 CFG codegen tests failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt RV64 CFG codegen tests: PASS\n";
    return 0;
}
