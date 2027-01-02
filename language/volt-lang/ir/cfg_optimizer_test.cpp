#include "cfg_optimizer.hpp"

#include <iostream>
#include <stdexcept>

int main() {
    using namespace volt::ir;
    using namespace volt::ir::cfg;
    Builder builder("fold_constants");
    const auto entry = builder.createBlock();
    builder.setInsertPoint(entry);
    const auto a = builder.constant(Type::I64, 6);
    const auto b = builder.constant(Type::I64, 7);
    const auto product = builder.binary(volt::ir::cfg::Op::Multiply, Type::I64, a, b);
    const auto c = builder.constant(Type::I64, 2);
    const auto sum = builder.binary(volt::ir::cfg::Op::Add, Type::I64, product, c);
    const auto check = builder.compare(volt::ir::cfg::Op::CompareEqual, sum, builder.constant(Type::I64, 44));
    builder.returnValue(Type::I1, check);
    const auto original = builder.finish();

    const auto optimized = optimize(original);
    if (!verify(optimized.function).valid()) throw std::runtime_error("optimized CFG must verify");
    if (optimized.stats.constantsFolded != 3) throw std::runtime_error("arithmetic and comparison constants must fold");
    for (const auto& ins : optimized.function.blocks.front().instructions) {
        if (ins.op == volt::ir::cfg::Op::Multiply || ins.op == volt::ir::cfg::Op::Add || ins.op == volt::ir::cfg::Op::CompareEqual)
            throw std::runtime_error("folded operations must become constants");
    }

    Builder trapBuilder("preserve_divide_by_zero");
    const auto trapEntry = trapBuilder.createBlock();
    trapBuilder.setInsertPoint(trapEntry);
    const auto one = trapBuilder.constant(Type::I32, 1);
    const auto zero = trapBuilder.constant(Type::I32, 0);
    const auto division = trapBuilder.binary(volt::ir::cfg::Op::Divide, Type::I32, one, zero);
    trapBuilder.returnValue(Type::I32, division);
    const auto trap = optimize(trapBuilder.finish());
    if (trap.stats.constantsFolded != 0 ||
        trap.function.blocks.front().instructions.back().op != volt::ir::cfg::Op::Divide)
        throw std::runtime_error("division by zero must not be folded");

    std::cout << "Volt CFG constant-folding tests: PASS\\n";
    return 0;
}
