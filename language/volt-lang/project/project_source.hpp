#pragma once

#include <string>
#include <vector>

namespace volt::project {

struct MainSource {
    std::vector<std::string> imports;
    std::string export_path;
    std::vector<std::string> print_literals;
};

// Parses the accepted project main.vl form. This is a project-configuration
// syntax layer, not the compiler's executable-code parser.
[[nodiscard]] MainSource parseMainSource(std::string source);

} // namespace volt::project
