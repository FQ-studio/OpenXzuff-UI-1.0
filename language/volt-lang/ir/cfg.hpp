#pragma once

#include "ir.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace volt::ir::cfg {

using BlockId = std::uint32_t;
using ValueId = std::uint32_t;

enum class Op : std::uint8_t {
    Constant, Add, Subtract, Multiply, Divide, Remainder, Negate, CompareEqual, CompareNotEqual, CompareLess, CompareLessEqual, Phi, Argument, Call
};
enum class TerminatorKind : std::uint8_t { None, Branch, ConditionalBranch, Return, ReturnVoid };

struct PhiIncoming { BlockId predecessor = 0; ValueId value = 0; };
struct Instruction {
    Op op = Op::Constant;
    ValueId result = 0;
    Type type = Type::Invalid;
    ValueId lhs = 0;
    ValueId rhs = 0;
    std::int64_t immediate = 0;
    std::vector<PhiIncoming> incoming;
    std::string callee;
    std::vector<ValueId> arguments;
};
struct Terminator {
    TerminatorKind kind = TerminatorKind::None;
    ValueId condition = 0;
    BlockId true_target = 0;
    BlockId false_target = 0;
    ValueId return_value = 0;
    Type return_type = Type::Invalid;
};
struct BasicBlock {
    BlockId id = 0;
    std::vector<Instruction> instructions;
    Terminator terminator;
};
struct Function {
    std::string name;
    BlockId entry = 0;
    std::vector<BasicBlock> blocks;
    std::vector<Type> parameterTypes;
    Type returnType = Type::I32;
    bool entryPoint = true;
};
struct Module {
    std::string entry;
    std::vector<Function> functions;
};
struct Diagnostic {
    std::string code;
    std::string message;
    BlockId block = 0;
    std::size_t instruction = 0;
};
struct Verification {
    std::vector<Diagnostic> diagnostics;
    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

[[nodiscard]] Verification verify(const Function& function);
[[nodiscard]] Verification verify(const Module& module);
[[nodiscard]] std::string format(const Function& function);
[[nodiscard]] std::string format(const Module& module);

class Builder final {
public:
    explicit Builder(std::string name);
    Builder(std::string name, std::vector<Type> parameterTypes, Type returnType, bool entryPoint);
    [[nodiscard]] BlockId createBlock();
    void setInsertPoint(BlockId block);
    [[nodiscard]] ValueId constant(Type type, std::int64_t value);
    [[nodiscard]] ValueId argument(Type type, std::uint32_t index);
    [[nodiscard]] ValueId call(Type type, std::string callee, std::vector<ValueId> arguments);
    [[nodiscard]] ValueId negate(Type type, ValueId operand);
    [[nodiscard]] ValueId binary(Op op, Type type, ValueId lhs, ValueId rhs);
    [[nodiscard]] ValueId compare(Op op, ValueId lhs, ValueId rhs);
    [[nodiscard]] ValueId phi(Type type, std::vector<PhiIncoming> incoming);
    void setPhiIncoming(ValueId result, std::vector<PhiIncoming> incoming);
    [[nodiscard]] Type valueType(ValueId value) const;
    void branch(BlockId target);
    void conditionalBranch(ValueId condition, BlockId ifTrue, BlockId ifFalse);
    void returnValue(Type type, ValueId value);
    void returnVoid();
    [[nodiscard]] Function finish() const;
private:
    [[nodiscard]] ValueId define(Instruction instruction);
    void requireOpen() const;
    void requireValue(ValueId value, Type type) const;
    [[nodiscard]] BasicBlock& currentBlock();
    Function function_;
    std::unordered_map<ValueId, Type> values_;
    BlockId nextBlock_ = 1;
    ValueId nextValue_ = 1;
    BlockId insertBlock_ = 0;
};

} // namespace volt::ir::cfg
