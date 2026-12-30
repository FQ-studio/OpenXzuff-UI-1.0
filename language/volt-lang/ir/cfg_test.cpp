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
