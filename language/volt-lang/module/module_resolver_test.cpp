#include "module_resolver.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void write(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << contents;
    if (!output) throw std::runtime_error("failed to create resolver fixture");
}
volt::frontend::ParseResult parse(const std::string& source) {
    return volt::frontend::BasicParser(volt::frontend::Lexer(source).scan()).parse();
}
bool hasCode(const volt::module::Resolution& result, const std::string& code) {
    for (const auto& diagnostic : result.diagnostics)
        if (diagnostic.code == code) return true;
    return false;
}
void testResolvesTransitiveImports(const fs::path& root) {
    write(root / "app.xl", "module app; import math; @main { return 0; }");
    write(root / "math.xl", "module math; import core.numeric; function add(a:i32,b:i32) returns i32 { return a+b; }");
    write(root / "core" / "numeric.xl", "module core.numeric; function zero() returns i32 { return 0; }");
    const auto entry = parse("module app; import math; @main { return 0; }");
    require(entry.valid(), "entry fixture must parse");
    const auto result = volt::module::resolveModules(root / "app.xl", entry.program);
    require(result.valid(), "valid transitive module graph must resolve");
    require(result.modules.size() == 3, "all three modules must be recorded");
    const auto math = std::find_if(result.modules.begin(), result.modules.end(),
        [](const auto& module) { return module.name == "math"; });
    require(math != result.modules.end(), "math module must be present");
    require(math->ast != nullptr && math->ast->root != nullptr,
        "resolved source modules must retain their parsed AST for compilation");
    require(math->functions.size() == 1, "math exported function interface must be collected");
    require(math->functions.front().name == "add" &&
        math->functions.front().parameter_types == std::vector<std::string>{"i32", "i32"} &&
        math->functions.front().result_type == "i32",
        "exported function name, parameter types and result type must be preserved");
}
void testResolvesBuiltinModule(const fs::path& root) {
    write(root / "builtin.xl", "module builtin; import System.Console; @main { return 0; }");
    const auto entry = parse("module builtin; import System.Console; @main { return 0; }");
    const auto result = volt::module::resolveModules(root / "builtin.xl", entry.program);
    require(result.valid(), "built-in System.Console module must resolve without a source file");
}
void testRejectsMissingImport(const fs::path& root) {
    write(root / "missing.xl", "module missing; import absent.module; @main { return 0; }");
    const auto entry = parse("module missing; import absent.module; @main { return 0; }");
    const auto result = volt::module::resolveModules(root / "missing.xl", entry.program);
    require(hasCode(result, "VMOD007"), "missing import must produce VMOD007");
}
void testRejectsNameMismatch(const fs::path& root) {
    write(root / "expected.xl", "module expected; import math; @main { return 0; }");
    write(root / "math.xl", "module wrong; function zero() returns i32 { return 0; }");
    const auto entry = parse("module expected; import math; @main { return 0; }");
    const auto result = volt::module::resolveModules(root / "expected.xl", entry.program);
    require(hasCode(result, "VMOD010"), "module declaration mismatch must produce VMOD010");
}
void testRejectsImportCycle(const fs::path& root) {
    write(root / "cycle.xl", "module cycle; import alpha; @main { return 0; }");
    write(root / "alpha.xl", "module alpha; import beta; function a() returns i32 { return 1; }");
    write(root / "beta.xl", "module beta; import alpha; function b() returns i32 { return 2; }");
    const auto entry = parse("module cycle; import alpha; @main { return 0; }");
    const auto result = volt::module::resolveModules(root / "cycle.xl", entry.program);
    require(hasCode(result, "VMOD004"), "cyclic imports must produce VMOD004");
}
void testRejectsTraversalName(const fs::path& root) {
    const auto entryPath = root / "traversal.xl";
    write(entryPath, "module traversal; @main { return 0; }");
    auto entry = parse("module traversal; @main { return 0; }");
    auto imported = std::make_unique<volt::frontend::AstNode>(
        volt::frontend::AstKind::ImportDecl, volt::frontend::SourceSpan{}, "../secret");
    entry.program.root->append(std::move(imported));
    const auto result = volt::module::resolveModules(entryPath, entry.program);
    require(hasCode(result, "VMOD006"), "invalid import name must be rejected");
}
} // namespace

int main() {
    try {
        const fs::path root = fs::temp_directory_path() / "volt-module-resolver-tests";
        fs::remove_all(root);
        fs::create_directories(root);
        testResolvesTransitiveImports(root / "valid");
        testResolvesBuiltinModule(root / "builtin");
        testRejectsMissingImport(root / "missing");
        testRejectsNameMismatch(root / "mismatch");
        testRejectsImportCycle(root / "cycle");
        testRejectsTraversalName(root / "traversal");
        fs::remove_all(root);
    } catch (const std::exception& error) {
        std::cerr << "Volt module resolver test failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt module resolver tests passed\n";
    return 0;
}
