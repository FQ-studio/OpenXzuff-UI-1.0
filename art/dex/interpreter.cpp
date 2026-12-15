#include "art/dex/interpreter.h"
#include <limits>

namespace art::dex {
namespace {
constexpr std::uint8_t opcode(std::uint16_t u) { return static_cast<std::uint8_t>(u & 0xffU); }
constexpr std::uint8_t aa(std::uint16_t u) { return static_cast<std::uint8_t>(u >> 8U); }
constexpr std::uint8_t a4(std::uint16_t u) { return static_cast<std::uint8_t>((u >> 8U) & 0x0fU); }
constexpr std::uint8_t b4(std::uint16_t u) { return static_cast<std::uint8_t>((u >> 12U) & 0x0fU); }
constexpr std::uint8_t low(std::uint16_t u) { return static_cast<std::uint8_t>(u & 0xffU); }
constexpr std::uint8_t high(std::uint16_t u) { return static_cast<std::uint8_t>(u >> 8U); }
}

Result execute(std::span<const std::uint16_t> code, std::uint16_t registers_size,
               std::span<const std::int32_t> arguments, std::size_t step_limit) noexcept {
    Result result{};
    if (code.empty()) { result.error = Error::EmptyCode; return result; }
    if (arguments.size() > registers_size) { result.error = Error::InvalidArgumentCount; return result; }

    std::vector<std::int32_t> v(registers_size, 0);
    const std::size_t arg_base = static_cast<std::size_t>(registers_size) - arguments.size();
    for (std::size_t i = 0; i < arguments.size(); ++i) v[arg_base + i] = arguments[i];

    std::size_t pc = 0;
    while (pc < code.size()) {
        if (result.steps++ >= step_limit) { result.error = Error::StepLimitExceeded; return result; }
        const std::uint16_t ins = code[pc++];
        const std::uint8_t op = opcode(ins);
        const std::uint8_t A = aa(ins);
        auto valid = [&](std::size_t r) { return r < v.size(); };

        switch (op) {
        case 0x00: // nop
            break;
        case 0x01: { // move vA, vB (12x)
            const auto dst = a4(ins), src = b4(ins);
            if (!valid(dst) || !valid(src)) { result.error = Error::InvalidRegister; return result; }
            v[dst] = v[src]; break;
        }
        case 0x02: { // move/from16 vAA, vBBBB
            if (pc >= code.size()) { result.error = Error::TruncatedInstruction; return result; }
            const auto src = code[pc++];
            if (!valid(A) || !valid(src)) { result.error = Error::InvalidRegister; return result; }
            v[A] = v[src]; break;
        }
        case 0x03: { // move/16 vAAAA, vBBBB
            if (pc + 1 >= code.size()) { result.error = Error::TruncatedInstruction; return result; }
            const auto dst = code[pc++], src = code[pc++];
            if (!valid(dst) || !valid(src)) { result.error = Error::InvalidRegister; return result; }
            v[dst] = v[src]; break;
        }
        case 0x0e: // return-void
            result.value = 0; return result;
        case 0x0f: // return vAA
            if (!valid(A)) { result.error = Error::InvalidRegister; return result; }
            result.value = v[A]; return result;
        case 0x12: { // const/4 vA, #+B
            const auto dst = a4(ins);
            int literal = static_cast<int>(b4(ins));
            if ((literal & 0x8) != 0) literal -= 16;
            if (!valid(dst)) { result.error = Error::InvalidRegister; return result; }
            v[dst] = literal; break;
        }
        case 0x13: { // const/16 vAA, #+BBBB
            if (pc >= code.size()) { result.error = Error::TruncatedInstruction; return result; }
            if (!valid(A)) { result.error = Error::InvalidRegister; return result; }
            v[A] = static_cast<std::int16_t>(code[pc++]); break;
        }
        case 0x14: { // const vAA, #+BBBBBBBB
            if (pc + 1 >= code.size()) { result.error = Error::TruncatedInstruction; return result; }
            if (!valid(A)) { result.error = Error::InvalidRegister; return result; }
            const std::uint32_t bits = static_cast<std::uint32_t>(code[pc]) |
                (static_cast<std::uint32_t>(code[pc + 1]) << 16U);
            pc += 2; v[A] = static_cast<std::int32_t>(bits); break;
        }
        case 0x90: case 0x91: case 0x92: { // add-int, sub-int, mul-int (23x)
            if (pc >= code.size()) { result.error = Error::TruncatedInstruction; return result; }
            const auto regs = code[pc++];
            const auto dst = A, src1 = low(regs), src2 = high(regs);
            if (!valid(dst) || !valid(src1) || !valid(src2)) { result.error = Error::InvalidRegister; return result; }
            const std::int32_t x = v[src1], y = v[src2];
            if (op == 0x90) v[dst] = static_cast<std::int32_t>(static_cast<std::uint32_t>(x) + static_cast<std::uint32_t>(y));
            else if (op == 0x91) v[dst] = static_cast<std::int32_t>(static_cast<std::uint32_t>(x) - static_cast<std::uint32_t>(y));
            else v[dst] = static_cast<std::int32_t>(static_cast<std::uint32_t>(x) * static_cast<std::uint32_t>(y));
            break;
        }
        default:
            result.error = Error::UnsupportedOpcode; return result;
        }
    }
    result.error = Error::MissingReturn;
    return result;
}
} // namespace art::dex
