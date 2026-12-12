#include "rv64_emitter.hpp"

#include <stdexcept>

namespace LuaX::Jit::RV64 {
namespace {
constexpr std::uint32_t kOpcodeOpImm = 0b0010011;
constexpr std::uint32_t kOpcodeOp = 0b0110011;
constexpr std::uint32_t kOpcodeJalr = 0b1100111;
}

void Emitter::validateRegister(Register reg) {
    if (reg > 31) {
        throw std::out_of_range("RV64 register index must be in [0, 31]");
    }
}

void Emitter::emitWord(std::uint32_t instruction) {
    words_.push_back(instruction);
    bytes_.push_back(static_cast<std::uint8_t>(instruction));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 8));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 16));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 24));
}

void Emitter::addi(Register rd, Register rs1, std::int32_t immediate) {
    validateRegister(rd);
    validateRegister(rs1);
    if (immediate < -2048 || immediate > 2047) {
        throw std::out_of_range("ADDI immediate must fit signed 12 bits");
    }

    const auto imm = static_cast<std::uint32_t>(immediate) & 0x0fffU;
    emitWord((imm << 20) | (std::uint32_t(rs1) << 15) |
             (0b000U << 12) | (std::uint32_t(rd) << 7) | kOpcodeOpImm);
}

void Emitter::add(Register rd, Register rs1, Register rs2) {
    validateRegister(rd);
    validateRegister(rs1);
    validateRegister(rs2);
    emitWord((0b0000000U << 25) | (std::uint32_t(rs2) << 20) |
             (std::uint32_t(rs1) << 15) | (0b000U << 12) |
             (std::uint32_t(rd) << 7) | kOpcodeOp);
}

void Emitter::sub(Register rd, Register rs1, Register rs2) {
    validateRegister(rd);
    validateRegister(rs1);
    validateRegister(rs2);
    emitWord((0b0100000U << 25) | (std::uint32_t(rs2) << 20) |
             (std::uint32_t(rs1) << 15) | (0b000U << 12) |
             (std::uint32_t(rd) << 7) | kOpcodeOp);
}

void Emitter::ret() {
    // RET is the canonical alias for JALR x0, 0(x1).
    emitWord((std::uint32_t(1) << 15) | (0b000U << 12) | kOpcodeJalr);
}

const std::vector<std::uint8_t>& Emitter::bytes() const noexcept {
    return bytes_;
}

const std::vector<std::uint32_t>& Emitter::words() const noexcept {
    return words_;
}

void Emitter::clear() noexcept {
    bytes_.clear();
    words_.clear();
}

} // namespace LuaX::Jit::RV64
