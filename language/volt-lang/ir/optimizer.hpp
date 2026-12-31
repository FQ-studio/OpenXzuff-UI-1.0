#pragma once

#include "ir.hpp"

#include <cstddef>

namespace volt::ir {

struct OptimizationStats {
    std::size_t constantsFolded = 0;
    std::size_t expressionsCommoned = 0;
    std::size_t instructionsRemoved = 0;
};

struct OptimizationResult {
    Function function;
    OptimizationStats stats;
};

// Runs checked constant folding, local common-subexpression elimination and
// dead-code elimination. Invalid input IR is rejected with std::invalid_argument.
[[nodiscard]] OptimizationResult optimize(const Function& function);

} // namespace volt::ir
