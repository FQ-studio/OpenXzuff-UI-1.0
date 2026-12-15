#pragma once
#include "art/dex/file.h"
#include "art/dex/interpreter.h"
#include "art/dex/verifier.h"
#include <cstdint>
#include <span>

namespace art::dex {
enum class PipelineError {
    None, RuntimeNotReady, IntegrityFailure, InvalidDex, MapListFailure, InvalidMethod, ArgumentCountMismatch, VerificationFailed,
    InterpreterFailed, OutOfMemory
};
struct MethodExecution {
    PipelineError error{PipelineError::None};
    VerifyResult verification{};
    Result execution{};
    explicit operator bool() const noexcept { return error == PipelineError::None; }
};
// Extracts a DEX method, verifies its supported bytecode, then executes it.
// The DexFile and its backing byte buffer must remain alive for this call.
MethodExecution execute_method(const DexFile& dex,
                               std::uint32_t class_def_index,
                               std::uint32_t method_index,
                               std::span<const std::int32_t> arguments = {},
                               std::size_t step_limit = 100000) noexcept;
} // namespace art::dex
