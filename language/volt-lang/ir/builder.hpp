#pragma once

#include "ir.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace volt::ir {

using ValueId = std::uint32_t;

// Stateful, type-checked construction API for the linear SSA IR.
// Values are assigned monotonically increasing nonzero IDs.
class FunctionBuilder {
public:
    explicit FunctionBuilder(std::string name);

    [[nodiscard]] ValueId constant(Type type, std::int64_t value);
    [[nodiscard]] ValueId negate(Type type, ValueId operand);
    [[nodiscard]] ValueId binary(Op op, Type type, ValueId lhs, ValueId rhs);
    void returnValue(Type type, ValueId value);
    void returnVoid();

    [[nodiscard]] Function finish() const;
    [[nodiscard]] bool terminated() const noexcept { return terminated_; }

private:
    [[nodiscard]] ValueId define(Instruction instruction);
    void requireOpen() const;
    void requireValue(ValueId value, Type type) const;

    Function function_;
    std::unordered_map<ValueId, Type> values_;
    ValueId nextValue_ = 1;
    bool terminated_ = false;
};

} // namespace volt::ir
