#pragma once

#include "../frontend/ast.hpp"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace volt::module {

struct ResolverOptions {
    std::vector<std::filesystem::path> search_paths;
    std::vector<std::string> built_in_modules{"System.Console"};
    std::size_t maximum_modules = 1024;
};

struct Diagnostic {
    std::string code;
    std::string message;
    std::filesystem::path source;
    std::size_t line = 1;
    std::size_t column = 1;
};

struct ExportedFunction {
    std::string name;
    std::vector<std::string> parameter_types;
    std::string result_type;
};

struct ModuleRecord {
    std::string name;
    std::filesystem::path path;
    std::vector<std::string> imports;
    std::vector<ExportedFunction> functions;
    std::shared_ptr<const frontend::AstProgram> ast;
};

struct Resolution {
    std::vector<ModuleRecord> modules;
    std::vector<Diagnostic> diagnostics;
    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

// Resolves every import reachable from entryProgram. Imported modules are parsed
// and their declared module names are checked before they enter the graph.
[[nodiscard]] Resolution resolveModules(
    const std::filesystem::path& entryPath,
    const frontend::AstProgram& entryProgram,
    ResolverOptions options = {});

} // namespace volt::module
