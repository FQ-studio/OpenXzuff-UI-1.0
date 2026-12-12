#pragma once

#include <cstdint>
#include <vector>

namespace LuaX::Jit::RV64 {

// Small RV64I machine-code emitter. This is the architecture backend
// foundation; it does not yet translate Luau VM bytecode or execute code.
class Emitter final {
public:
    using Register = std::uint8_t;

    void addi(Register rd, Register rs1, std::int32_t immediate);
    void add(Register rd, Register rs1, Register rs2);
    void sub(Register rd, Register rs1, Register rs2);
    void ret();

    [[nodiscard]] const std::vector<std::uint8_t>& bytes() const noexcept;
    [[nodiscard]] const std::vector<std::uint32_t>& words() const noexcept;
    void clear() noexcept;

private:
    static void validateRegister(Register reg);
    void emitWord(std::uint32_t instruction);

    std::vector<std::uint8_t> bytes_;
    std::vector<std::uint32_t> words_;
};

} // namespace LuaX::Jit::RV64
