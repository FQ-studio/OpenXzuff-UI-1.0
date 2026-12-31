#pragma once

#include "ir.hpp"

#include <string>

namespace volt::ir {

// Stable, deterministic textual representation intended for diagnostics and tests.
[[nodiscard]] std::string format(const Function& function);

} // namespace volt::ir
