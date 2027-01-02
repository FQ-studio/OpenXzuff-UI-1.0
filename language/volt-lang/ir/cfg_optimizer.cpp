#include "cfg_optimizer.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace volt::ir::cfg {
namespace {

bool fits(Type type, std::int64_t value) {
    if (type == Type::I64) return true;
    if (type == Type::I32)
        return value >= std::numeric_limits<std::int32_t>::min() &&
               value <= std::numeric_limits<std::int32_t>::max();
    if (type == Type::I1) return value == 0 || value == 1;
    return false;
}

bool evaluate(const Instruction& ins, std::int64_t lhs, std::int64_t rhs,
              std::int64_t& value) {
    switch (ins.op) {
    case Op::Add:
        if ((rhs > 0 && lhs > std::numeric_limits<std::int64_t>::max() - rhs) ||
            (rhs < 0 && lhs < std::numeric_limits<std::int64_t>::min() - rhs)) return false;
        value = lhs + rhs;
        return fits(ins.type, value);
    case Op::Subtract:
        if ((rhs < 0 && lhs > std::numeric_limits<std::int64_t>::max() + rhs) ||
            (rhs > 0 && lhs < std::numeric_limits<std::int64_t>::min() + rhs)) return false;
        value = lhs - rhs;
        return fits(ins.type, value);
    case Op::Multiply:
        if (lhs == 0 || rhs == 0) value = 0;
        else {
            if ((lhs == -1 && rhs == std::numeric_limits<std::int64_t>::min()) ||
                (rhs == -1 && lhs == std::numeric_limits<std::int64_t>::min())) return false;
            if (lhs > 0) {
                if ((rhs > 0 && lhs > std::numeric_limits<std::int64_t>::max() / rhs) ||
                    (rhs < 0 && rhs < std::numeric_limits<std::int64_t>::min() / lhs)) return false;
            } else if ((rhs > 0 && lhs < std::numeric_limits<std::int64_t>::min() / rhs) ||
                       (rhs < 0 && lhs < std::numeric_limits<std::int64_t>::max() / rhs)) return false;
            value = lhs * rhs;
        }
        return fits(ins.type, value);
    case Op::Divide:
        if (rhs == 0 || (lhs == std::numeric_limits<std::int64_t>::min() && rhs == -1)) return false;
        value = lhs / rhs;
        return fits(ins.type, value);
    case Op::Remainder:
        if (rhs == 0 || (lhs == std::numeric_limits<std::int64_t>::min() && rhs == -1)) return false;
        value = lhs % rhs;
        return fits(ins.type, value);
    case Op::Negate:
        if (lhs == std::numeric_limits<std::int64_t>::min()) return false;
        value = -lhs;
        return fits(ins.type, value);
    case Op::CompareEqual: value = lhs == rhs; return true;
    case Op::CompareNotEqual: value = lhs != rhs; return true;
    case Op::CompareLess: value = lhs < rhs; return true;
    case Op::CompareLessEqual: value = lhs <= rhs; return true;
    default: return false;
    }
}

} // namespace

OptimizationResult optimize(const Function& function) {
    const Verification input = verify(function);
    if (!input.valid()) throw std::invalid_argument("cannot optimize invalid Volt CFG");

    OptimizationResult result;
    result.function = function;
    std::unordered_map<ValueId, std::int64_t> constants;

    for (auto& block : result.function.blocks) {
        for (auto& ins : block.instructions) {
            if (ins.op == Op::Constant) {
                constants.emplace(ins.result, ins.immediate);
                continue;
            }
            if (ins.op == Op::Phi || ins.op == Op::Parameter || ins.op == Op::Call) continue;
            const auto left = constants.find(ins.lhs);
            if (left == constants.end()) continue;
            std::int64_t rightValue = 0;
            if (ins.op != Op::Negate) {
                const auto right = constants.find(ins.rhs);
                if (right == constants.end()) continue;
                rightValue = right->second;
            }
            std::int64_t folded = 0;
            if (!evaluate(ins, left->second, rightValue, folded)) continue;
            ins.op = Op::Constant;
            ins.lhs = 0;
            ins.rhs = 0;
            ins.immediate = folded;
            constants.emplace(ins.result, folded);
            ++result.stats.constantsFolded;
        }
    }

    const Verification output = verify(result.function);
    if (!output.valid()) throw std::logic_error("Volt CFG optimizer produced invalid CFG");
    return result;
}

} // namespace volt::ir::cfg
