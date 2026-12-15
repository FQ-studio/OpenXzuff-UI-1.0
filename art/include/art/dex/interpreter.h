#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace art::dex {

enum class Error {
    None, EmptyCode, InvalidRegister, InvalidArgumentCount,
    UnsupportedOpcode, TruncatedInstruction, StepLimitExceeded,
    MissingReturn
};

struct Result {
    Error error{Error::None};
    std::int32_t value{0};
    std::size_t steps{0};
    explicit operator bool() const noexcept { return error == Error::None; }
};

// Executes a verified subset of Dalvik/DEX 16-bit code units.
// Arguments are placed in the final ins_size registers, as required by DEX.
Result execute(std::span<const std::uint16_t> code,
               std::uint16_t registers_size,
               std::span<const std::int32_t> arguments = {},
               std::size_t step_limit = 100000) noexcept;

} // namespace art::dex
