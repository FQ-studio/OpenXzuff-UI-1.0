#include "cfg.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
int fail(const char* message) { std::cerr << "FAIL: " << message << '\n'; return 1; }
bool hasCode(const volt::ir::cfg::Verification& result, const char* code) {
    for (const auto& diagnostic : result.diagnostics) if (diagnostic.code == code) return true;
    return false;
}
}
int main() {
    using namespace volt::ir;
    using namespace volt::ir::cfg;
    Builder builder("choose");
    const BlockId entry = builder.createBlock();
    const BlockId yes = builder.createBlock();
    const BlockId no = builder.createBlock();
    const BlockId merge = builder.createBlock();
    builder.setInsertPoint(entry);
    const ValueId condition = builder.constant(Type::I1, 1);
    builder.conditionalBranch(condition, yes, no);
    builder.setInsertPoint(yes);
    const ValueId ten = builder.constant(Type::I32, 10);
    builder.branch(merge);
    builder.setInsertPoint(no);
    const ValueId twenty = builder.constant(Type::I32, 20);
    builder.branch(merge);
    builder.setInsertPoint(merge);
    const ValueId selected = builder.phi(Type::I32, {{yes, ten}, {no, twenty}});
    builder.returnValue(Type::I32, selected);
    const volt::ir::cfg::Function function = builder.finish();
    if (!verify(function).valid()) return fail("valid diamond CFG verifies");
    const std::string text = format(function);
    if (text.find("cond_branch") == std::string::npos ||
        text.find("phi i32") == std::string::npos ||
        text.find("return i32") == std::string::npos)
        return fail("CFG formatter prints control flow and phi nodes");

    volt::ir::cfg::Function badCondition = function;
    badCondition.blocks.front().terminator.condition = 0;
    if (!hasCode(verify(badCondition), "VCFG017"))
        return fail("undefined branch condition is rejected");

    volt::ir::cfg::Function badPhi = function;
    badPhi.blocks.back().instructions.front().incoming.pop_back();
    if (!hasCode(verify(badPhi), "VCFG022"))
        return fail("phi predecessor mismatch is rejected");

    volt::ir::cfg::Function badTarget = function;
    badTarget.blocks.front().terminator.true_target = 999;
    if (!hasCode(verify(badTarget), "VCFG006"))
        return fail("unknown branch target is rejected");

    volt::ir::cfg::Function unterminated = function;
    unterminated.blocks.back().terminator = {};
    if (!hasCode(verify(unterminated), "VCFG005"))
        return fail("unterminated block is rejected");

    volt::ir::cfg::Function malformedBranch = function;
    malformedBranch.blocks.front().terminator.return_type = Type::I32;
    if (!hasCode(verify(malformedBranch), "VCFG026"))
        return fail("branch terminators reject unrelated return fields");

    volt::ir::cfg::Function unknownTerminator = function;
    unknownTerminator.blocks.back().terminator.kind = static_cast<TerminatorKind>(255);
    if (!hasCode(verify(unknownTerminator), "VCFG026"))
        return fail("unknown terminator kinds are rejected");

    volt::ir::cfg::Function unknownOpcode = function;
    unknownOpcode.blocks.front().instructions.front().op = static_cast<volt::ir::cfg::Op>(255);
    if (!hasCode(verify(unknownOpcode), "VCFG027"))
        return fail("unknown instruction opcodes are rejected");


    Builder comparisonBuilder("compare_i32");
    const BlockId compareEntry = comparisonBuilder.createBlock();
    comparisonBuilder.setInsertPoint(compareEntry);
    const ValueId left = comparisonBuilder.constant(Type::I32, 7);
    const ValueId right = comparisonBuilder.constant(Type::I32, 9);
    const ValueId less = comparisonBuilder.compare(volt::ir::cfg::Op::CompareLess, left, right);
    comparisonBuilder.returnValue(Type::I1, less);
    const auto comparisonFunction = comparisonBuilder.finish();
    if (!verify(comparisonFunction).valid())
        return fail("i32 comparison operands with i1 result verify");

    volt::ir::cfg::Function mismatchedComparison = comparisonFunction;
    mismatchedComparison.blocks.front().instructions.back().rhs = less;
    if (!hasCode(verify(mismatchedComparison), "VCFG018"))
        return fail("comparison rejects mismatched operand types");

    bool rejectedWideConstant = false;
    try {
        Builder invalidConstant("invalid_i8_constant");
        const auto block = invalidConstant.createBlock();
        invalidConstant.setInsertPoint(block);
        (void)invalidConstant.constant(Type::I8, 128);
    } catch (const std::invalid_argument&) { rejectedWideConstant = true; }
    if (!rejectedWideConstant)
        return fail("builder rejects constants outside their declared integer width");

    volt::ir::cfg::Function malformedConstant = comparisonFunction;
    malformedConstant.blocks.front().instructions.front().immediate = 128;
    malformedConstant.blocks.front().instructions.front().type = Type::I8;
    if (!hasCode(verify(malformedConstant), "VCFG025"))
        return fail("verifier rejects out-of-range integer constants");

    bool rejected = false;
    try {
        Builder invalid("invalid");
        const auto block = invalid.createBlock();
        invalid.setInsertPoint(block);
        const auto value = invalid.constant(Type::I32, 1);
        invalid.returnValue(Type::I32, value);
        invalid.returnVoid();
    } catch (const std::logic_error&) { rejected = true; }
    if (!rejected) return fail("builder rejects instructions after terminator");

    std::cout << "Volt CFG IR tests: PASS\n";
    return 0;
}
