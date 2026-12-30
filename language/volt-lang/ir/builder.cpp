#include "builder.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

namespace volt::ir {
namespace {

bool isInteger(Type type) noexcept {
    return type == Type::I1 || type == Type::I8 || type == Type::I16 ||
           type == Type::I32 || type == Type::I64;
}

} // namespace

FunctionBuilder::FunctionBuilder(std::string name) {
    function_.name = std::move(name);
}

void FunctionBuilder::requireOpen() const {
    if (terminated_) throw std::logic_error("cannot append instructions after a return");
}

void FunctionBuilder::requireValue(ValueId value, Type type) const {
    const auto found = values_.find(value);
    if (value == 0 || found == values_.end())
        throw std::invalid_argument("IR builder operand is not defined");
    if (found->second != type)
        throw std::invalid_argument("IR builder operand type mismatch");
}

ValueId FunctionBuilder::define(Instruction instruction) {
    requireOpen();
    if (nextValue_ == 0 || nextValue_ == std::numeric_limits<ValueId>::max())
        throw std::overflow_error("IR builder exhausted SSA value identifiers");
    instruction.result = nextValue_++;
    const ValueId result = instruction.result;
    function_.instructions.push_back(instruction);
    values_.emplace(result, instruction.type);
    return result;
}

ValueId FunctionBuilder::constant(Type type, std::int64_t value) {
    requireOpen();
    if (!isInteger(type)) throw std::invalid_argument("IR constants require an integer type");
    Instruction instruction{};
    instruction.op = Op::Constant;
    instruction.type = type;
    instruction.immediate = value;
    return define(instruction);
}

ValueId FunctionBuilder::negate(Type type, ValueId operand) {
    requireOpen();
    if (!isInteger(type)) throw std::invalid_argument("IR negate requires an integer type");
    requireValue(operand, type);
    Instruction instruction{};
    instruction.op = Op::Negate;
    instruction.type = type;
    instruction.lhs = operand;
    return define(instruction);
}

ValueId FunctionBuilder::binary(Op op, Type type, ValueId lhs, ValueId rhs) {
    requireOpen();
    if (op != Op::Add && op != Op::Subtract && op != Op::Multiply && op != Op::Divide)
        throw std::invalid_argument("IR builder binary operation is not arithmetic");
    if (!isInteger(type)) throw std::invalid_argument("IR arithmetic requires an integer type");
    requireValue(lhs, type);
    requireValue(rhs, type);
    Instruction instruction{};
    instruction.op = op;
    instruction.type = type;
    instruction.lhs = lhs;
    instruction.rhs = rhs;
    return define(instruction);
}

void FunctionBuilder::returnValue(Type type, ValueId value) {
    requireOpen();
    if (!isInteger(type)) throw std::invalid_argument("value return requires an integer type");
    requireValue(value, type);
    Instruction instruction{};
    instruction.op = Op::Return;
    instruction.type = type;
    instruction.lhs = value;
    function_.instructions.push_back(instruction);
    terminated_ = true;
}

void FunctionBuilder::returnVoid() {
    requireOpen();
    Instruction instruction{};
    instruction.op = Op::Return;
    instruction.type = Type::Invalid;
    function_.instructions.push_back(instruction);
    terminated_ = true;
}

Function FunctionBuilder::finish() const {
    if (!terminated_) throw std::logic_error("IR function must end with a return");
    const Verification verification = verify(function_);
    if (!verification.valid())
        throw std::logic_error("IR builder produced invalid function: " +
                               verification.diagnostics.front().code);
    return function_;
}

} // namespace volt::ir
