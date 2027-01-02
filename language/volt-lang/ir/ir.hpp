#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace volt::ir {

enum class Type : std::uint8_t { Invalid, I1, I8, I16, I32, I64, F32, F64 };
enum class Op : std::uint8_t { Constant, Add, Subtract, Multiply, Divide, Negate, Return };

struct Instruction {
    Op op = Op::Constant;
    std::uint32_t result = 0;
    Type type = Type::Invalid;
    std::uint32_t lhs = 0;
    std::uint32_t rhs = 0;
    std::int64_t immediate = 0;
};

struct Function {
    std::string name;
    std::vector<Instruction> instructions;
};

struct Diagnostic {
    std::string code;
    std::string message;
    std::size_t instruction = 0;
};

struct Verification {
    std::vector<Diagnostic> diagnostics;
    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

[[nodiscard]] const char* typeName(Type type) noexcept;
[[nodiscard]] Verification verify(const Function& function);

} // namespace volt::ir
