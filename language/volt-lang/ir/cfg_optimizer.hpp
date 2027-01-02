#pragma once

#include "cfg.hpp"

#include <cstddef>

namespace volt::ir::cfg {

struct OptimizationStats {
    std::size_t constantsFolded = 0;
};

struct OptimizationResult {
    Function function;
    OptimizationStats stats;
};

// Folds integer arithmetic and comparisons whose operands are compile-time constants.
// Operations that would trap or overflow are deliberately left unchanged.
[[nodiscard]] OptimizationResult optimize(const Function& function);

} // namespace volt::ir::cfg
