#include "optimizer.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace volt::ir {
namespace {

bool addChecked(std::int64_t a, std::int64_t b, std::int64_t& out) {
    if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b)) return false;
    out = a + b;
    return true;
}

bool subChecked(std::int64_t a, std::int64_t b, std::int64_t& out) {
    if ((b < 0 && a > std::numeric_limits<std::int64_t>::max() + b) ||
        (b > 0 && a < std::numeric_limits<std::int64_t>::min() + b)) return false;
    out = a - b;
    return true;
}

bool mulChecked(std::int64_t a, std::int64_t b, std::int64_t& out) {
    if (a == 0 || b == 0) { out = 0; return true; }
    if ((a == -1 && b == std::numeric_limits<std::int64_t>::min()) ||
        (b == -1 && a == std::numeric_limits<std::int64_t>::min())) return false;
    if (a > 0) {
        if (b > 0 && a > std::numeric_limits<std::int64_t>::max() / b) return false;
        if (b < 0 && b < std::numeric_limits<std::int64_t>::min() / a) return false;
    } else {
        if (b > 0 && a < std::numeric_limits<std::int64_t>::min() / b) return false;
        if (b < 0 && a < std::numeric_limits<std::int64_t>::max() / b) return false;
    }
    out = a * b;
    return true;
}

bool fitsType(Type type, std::int64_t value) {
    switch (type) {
    case Type::I1: return value >= 0 && value <= 1;
    case Type::I8: return value >= -128 && value <= 127;
    case Type::I16: return value >= -32768 && value <= 32767;
    case Type::I32:
        return value >= std::numeric_limits<std::int32_t>::min() &&
               value <= std::numeric_limits<std::int32_t>::max();
    case Type::I64: return true;
    default: return false;
    }
}

bool evaluate(Op op, std::int64_t a, std::int64_t b, std::int64_t& out) {
    switch (op) {
    case Op::Add: return addChecked(a, b, out);
    case Op::Subtract: return subChecked(a, b, out);
    case Op::Multiply: return mulChecked(a, b, out);
    case Op::Divide:
        if (b == 0 || (a == std::numeric_limits<std::int64_t>::min() && b == -1))
            return false;
        out = a / b;
        return true;
    case Op::Negate:
        if (a == std::numeric_limits<std::int64_t>::min()) return false;
        out = -a;
        return true;
    default: return false;
    }
}

using ExpressionKey = std::tuple<unsigned, unsigned, std::uint32_t,
                                 std::uint32_t, std::int64_t>;

std::uint32_t resolve(std::uint32_t id,
                      const std::unordered_map<std::uint32_t, std::uint32_t>& aliases) {
    while (id != 0) {
        const auto found = aliases.find(id);
        if (found == aliases.end()) break;
        id = found->second;
    }
    return id;
}

} // namespace

OptimizationResult optimize(const Function& function) {
    if (!verify(function).valid())
        throw std::invalid_argument("cannot optimize invalid Volt IR");

    OptimizationResult result;
    result.function.name = function.name;

    std::unordered_map<std::uint32_t, std::int64_t> constants;
    std::unordered_map<std::uint32_t, std::uint32_t> aliases;
    std::map<ExpressionKey, std::uint32_t> expressions;
    std::vector<Instruction> rewritten;
    rewritten.reserve(function.instructions.size());

    for (Instruction ins : function.instructions) {
        ins.lhs = resolve(ins.lhs, aliases);
        ins.rhs = resolve(ins.rhs, aliases);

        if (ins.op == Op::Negate) {
            const auto value = constants.find(ins.lhs);
            std::int64_t folded = 0;
            if (value != constants.end() && evaluate(ins.op, value->second, 0, folded) && fitsType(ins.type, folded)) {
                ins.op = Op::Constant;
                ins.immediate = folded;
                ins.lhs = 0;
                ++result.stats.constantsFolded;
            }
        } else if (ins.op == Op::Add || ins.op == Op::Subtract ||
                   ins.op == Op::Multiply || ins.op == Op::Divide) {
            const auto left = constants.find(ins.lhs);
            const auto right = constants.find(ins.rhs);
            std::int64_t folded = 0;
            if (left != constants.end() && right != constants.end() &&
                evaluate(ins.op, left->second, right->second, folded) && fitsType(ins.type, folded)) {
                ins.op = Op::Constant;
                ins.immediate = folded;
                ins.lhs = 0;
                ins.rhs = 0;
                ++result.stats.constantsFolded;
            }
        }

        if (ins.op == Op::Return) {
            if (ins.lhs != 0) ins.lhs = resolve(ins.lhs, aliases);
            rewritten.push_back(ins);
            continue;
        }

        std::uint32_t keyLhs = ins.lhs;
        std::uint32_t keyRhs = ins.rhs;
        if (ins.op == Op::Add || ins.op == Op::Multiply) {
            if (keyRhs < keyLhs) std::swap(keyLhs, keyRhs);
        }
        const ExpressionKey key{static_cast<unsigned>(ins.op),
                                static_cast<unsigned>(ins.type),
                                keyLhs, keyRhs,
                                ins.op == Op::Constant ? ins.immediate : 0};
        const auto existing = expressions.find(key);
        if (existing != expressions.end()) {
            aliases.emplace(ins.result, existing->second);
            ++result.stats.expressionsCommoned;
            continue;
        }

        expressions.emplace(key, ins.result);
        if (ins.op == Op::Constant) constants.emplace(ins.result, ins.immediate);
        rewritten.push_back(ins);
    }

    std::unordered_map<std::uint32_t, std::size_t> uses;
    std::vector<Instruction> liveReversed;
    liveReversed.reserve(rewritten.size());
    for (auto it = rewritten.rbegin(); it != rewritten.rend(); ++it) {
        const Instruction& ins = *it;
        if (ins.op != Op::Return && uses[ins.result] == 0) {
            ++result.stats.instructionsRemoved;
            continue;
        }
        liveReversed.push_back(ins);
        if (ins.op == Op::Return) {
            if (ins.lhs != 0) ++uses[ins.lhs];
        } else if (ins.op == Op::Negate) {
            ++uses[ins.lhs];
        } else if (ins.op != Op::Constant) {
            ++uses[ins.lhs];
            ++uses[ins.rhs];
        }
    }
    result.function.instructions.assign(liveReversed.rbegin(), liveReversed.rend());

    if (!verify(result.function).valid())
        throw std::logic_error("Volt IR optimizer produced invalid IR");
    return result;
}

} // namespace volt::ir
