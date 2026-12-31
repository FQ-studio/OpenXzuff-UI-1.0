#pragma once

#include <string>
#include <vector>

namespace volt::hardware {

struct Component {
    std::string name;
    std::string type;
    std::string capacity;
    std::string width;
    std::string clock;
    std::string storage_formula;
};

struct Chip {
    std::string name;
    std::vector<std::string> uses;
};

struct Program {
    std::string source_name;
    bool imports_hardware = false;
    std::vector<std::string> includes;
    std::vector<Component> components;
    std::vector<Chip> chips;
};

struct Diagnostic {
    std::string code;
    std::string message;
};

struct Validation {
    std::vector<Diagnostic> diagnostics;
    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

// Parses the author's preserved .vl Hardware declarations without rewriting
// their spelling or assigning unspecified electrical/RTL semantics.
[[nodiscard]] Program parse(std::string source, std::string sourceName);

// Validates a set of source units together so include and chip-use references
// can be resolved across files.
[[nodiscard]] Validation validate(const std::vector<Program>& programs);

} // namespace volt::hardware
