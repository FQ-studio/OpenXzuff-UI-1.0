#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace art::dex {
enum class VerifyError {
    None, EmptyCode, InvalidRegister, TruncatedInstruction,
    UnsupportedOpcode, MissingReturn, ReturnNotAtEnd,
    InvalidRegisterWindow
};
struct VerifyResult {
    VerifyError error{VerifyError::None};
    std::size_t code_unit_offset{0};
    explicit operator bool() const noexcept { return error == VerifyError::None; }
};
// Structural verifier for the opcode subset currently implemented by ART Minimal.
// It rejects every opcode not supported by the matching interpreter.
VerifyResult verify(std::span<const std::uint16_t> code,
                    std::uint16_t registers_size,
                    std::uint16_t ins_size) noexcept;
} // namespace art::dex
