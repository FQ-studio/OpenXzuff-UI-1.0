#include "optimizer.hpp"

#include <cassert>
#include <cstdint>
#include <limits>
#include <stdexcept>

// Keep regression checks active in Release builds where NDEBUG disables assert.
#undef assert
#define assert(condition) do { if (!(condition)) return __LINE__; } while (false)

using namespace volt::ir;

int main() {
    Function arithmetic{"fold", {
        {Op::Constant, 1, Type::I32, 0, 0, 20},
        {Op::Constant, 2, Type::I32, 0, 0, 22},
        {Op::Add, 3, Type::I32, 1, 2, 0},
        {Op::Return, 0, Type::I32, 3, 0, 0}
    }};
    auto folded = optimize(arithmetic);
    assert(verify(folded.function).valid());
    assert(folded.stats.constantsFolded == 1);
    assert(folded.function.instructions.size() == 2);
    assert(folded.function.instructions[0].op == Op::Constant);
    assert(folded.function.instructions[0].immediate == 42);
    assert(folded.function.instructions[1].lhs == folded.function.instructions[0].result);

    Function common{"cse", {
        {Op::Constant, 1, Type::I32, 0, 0, 7},
        {Op::Constant, 2, Type::I32, 0, 0, 9},
        {Op::Add, 3, Type::I32, 1, 2, 0},
        {Op::Add, 4, Type::I32, 2, 1, 0},
        {Op::Return, 0, Type::I32, 4, 0, 0}
    }};
    auto commoned = optimize(common);
    assert(commoned.stats.expressionsCommoned == 1);
    assert(commoned.function.instructions.back().lhs == 3);

    Function dead{"dead", {
        {Op::Constant, 1, Type::I32, 0, 0, 100},
        {Op::Constant, 2, Type::I32, 0, 0, 42},
        {Op::Return, 0, Type::I32, 2, 0, 0}
    }};
    auto cleaned = optimize(dead);
    assert(cleaned.stats.instructionsRemoved == 1);
    assert(cleaned.function.instructions.size() == 2);

    Function overflow{"overflow", {
        {Op::Constant, 1, Type::I64, 0, 0, std::numeric_limits<std::int64_t>::max()},
        {Op::Constant, 2, Type::I64, 0, 0, 1},
        {Op::Add, 3, Type::I64, 1, 2, 0},
        {Op::Return, 0, Type::I64, 3, 0, 0}
    }};
    auto safe = optimize(overflow);
    assert(safe.stats.constantsFolded == 0);
    assert(safe.function.instructions[2].op == Op::Add);

    Function narrowOverflow{"narrow-overflow", {
        {Op::Constant, 1, Type::I8, 0, 0, 120},
        {Op::Constant, 2, Type::I8, 0, 0, 10},
        {Op::Add, 3, Type::I8, 1, 2, 0},
        {Op::Return, 0, Type::I8, 3, 0, 0}
    }};
    auto narrowSafe = optimize(narrowOverflow);
    assert(narrowSafe.stats.constantsFolded == 0);
    assert(narrowSafe.function.instructions[2].op == Op::Add);

    Function divideZero{"divide-zero", {
        {Op::Constant, 1, Type::I32, 0, 0, 10},
        {Op::Constant, 2, Type::I32, 0, 0, 0},
        {Op::Divide, 3, Type::I32, 1, 2, 0},
        {Op::Return, 0, Type::I32, 3, 0, 0}
    }};
    auto safeDivide = optimize(divideZero);
    assert(safeDivide.stats.constantsFolded == 0);
    assert(safeDivide.function.instructions[2].op == Op::Divide);

    bool rejected = false;
    try {
        Function invalid{"bad", {{Op::Return, 0, Type::I32, 99, 0, 0}}};
        (void)optimize(invalid);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
    return 0;
}
