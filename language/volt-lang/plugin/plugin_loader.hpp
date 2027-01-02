#pragma once
#include "plugin.hpp"
#include <string>
namespace volt::plugin {
[[nodiscard]] bool load_dynamic_plugin(Registry& registry,
    const std::string& path, std::string& error);
} // namespace volt::plugin
