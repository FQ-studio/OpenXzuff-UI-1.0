#include "module_resolver.hpp"

#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace volt::module {
namespace {

using frontend::AstKind;
using frontend::AstNode;

bool identifierSegment(std::string_view value) {
    if (value.empty()) return false;
    const auto first = static_cast<unsigned char>(value.front());
    if (!((first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') || first == '_'))
        return false;
    return std::all_of(value.begin() + 1, value.end(), [](char ch) {
        const auto c = static_cast<unsigned char>(ch);
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9') || c == '_';
    });
}

bool validModuleName(std::string_view name) {
    std::size_t begin = 0;
    while (begin < name.size()) {
        const std::size_t end = name.find('.', begin);
        const auto segment = name.substr(begin,
            end == std::string_view::npos ? name.size() - begin : end - begin);
        if (!identifierSegment(segment)) return false;
        if (end == std::string_view::npos) return true;
        begin = end + 1;
    }
    return false;
}

std::string declaredModule(const frontend::AstProgram& program) {
    if (program.root == nullptr) return {};
    std::string name;
    for (const auto& child : program.root->children) {
        if (child->kind != AstKind::ModuleDecl) continue;
        if (!name.empty()) return {};
        name = child->value;
    }
    return name;
}

std::vector<std::string> importsOf(const frontend::AstProgram& program) {
    std::vector<std::string> imports;
    if (program.root == nullptr) return imports;
    for (const auto& child : program.root->children)
        if (child->kind == AstKind::ImportDecl) imports.push_back(child->value);
    return imports;
}

std::vector<ExportedFunction> exportedFunctionsOf(const frontend::AstProgram& program) {
    std::vector<ExportedFunction> functions;
    if (program.root == nullptr) return functions;
    for (const auto& child : program.root->children) {
        if (child->kind != AstKind::FunctionDecl) continue;
        ExportedFunction function;
        function.name = child->value;
        for (const auto& member : child->children) {
            if (member->kind == AstKind::ParameterDecl) {
                function.parameter_types.push_back(
                    member->children.empty() ? std::string{} : member->children.front()->value);
            } else if (member->kind == AstKind::TypeExpr) {
                function.result_type = member->value;
            }
        }
        functions.push_back(std::move(function));
    }
    return functions;
}

bool isWithin(const std::filesystem::path& child, const std::filesystem::path& root) {
    const auto relative = child.lexically_relative(root);
    if (relative.empty()) return child == root;
    return *relative.begin() != "..";
}

class Resolver final {
public:
    explicit Resolver(ResolverOptions options) : options_(std::move(options)) {}

    Resolution run(const std::filesystem::path& entryPath,
                   const frontend::AstProgram& entryProgram) {
        std::error_code error;
        const auto entry = std::filesystem::weakly_canonical(entryPath, error);
        if (error || !std::filesystem::is_regular_file(entry)) {
            report("VMOD001", "entry source file cannot be resolved", entryPath);
            return std::move(result_);
        }
        for (auto& root : options_.search_paths) {
            const auto canonical = std::filesystem::weakly_canonical(root, error);
            if (!error && std::filesystem::is_directory(canonical))
                roots_.push_back(canonical);
            error.clear();
        }
        roots_.push_back(entry.parent_path());

        const auto name = declaredModule(entryProgram);
        if (!name.empty() && !validModuleName(name))
            report("VMOD002", "entry module declaration has an invalid qualified name", entry);
        visitImports(entry, entryProgram, 0);
        return std::move(result_);
    }

private:
    void report(std::string code, std::string message,
                const std::filesystem::path& source) {
        result_.diagnostics.push_back({std::move(code), std::move(message), source, 1, 1});
    }

    std::filesystem::path locate(const std::string& moduleName,
                                 const std::filesystem::path& importer) {
        if (!validModuleName(moduleName)) return {};
        std::filesystem::path relative;
        std::size_t begin = 0;
        while (begin < moduleName.size()) {
            const std::size_t end = moduleName.find('.', begin);
            relative /= moduleName.substr(begin,
                end == std::string::npos ? moduleName.size() - begin : end - begin);
            if (end == std::string::npos) break;
            begin = end + 1;
        }
        std::vector<std::filesystem::path> searchRoots{importer.parent_path()};
        searchRoots.insert(searchRoots.end(), roots_.begin(), roots_.end());
        std::unordered_set<std::string> seen;
        for (const auto& root : searchRoots) {
            const auto normalizedRoot = std::filesystem::weakly_canonical(root);
            if (!seen.insert(normalizedRoot.generic_string()).second) continue;
            const std::filesystem::path candidates[] = {
                normalizedRoot / (relative.generic_string() + ".xl"),
                normalizedRoot / relative / "mod.xl"
            };
            for (const auto& candidate : candidates) {
                std::error_code error;
                if (!std::filesystem::is_regular_file(candidate, error) || error) continue;
                const auto canonical = std::filesystem::canonical(candidate, error);
                if (!error && isWithin(canonical, normalizedRoot)) return canonical;
            }
        }
        return {};
    }

    void visitImports(const std::filesystem::path& path,
                      const frontend::AstProgram& program, std::size_t depth,
                      std::shared_ptr<const frontend::AstProgram> retainedAst = {}) {
        if (depth > options_.maximum_modules || result_.modules.size() >= options_.maximum_modules) {
            report("VMOD003", "module graph exceeds the configured module limit", path);
            return;
        }
        const std::string canonical = path.generic_string();
        if (visited_.contains(canonical)) return;
        if (!active_.insert(canonical).second) {
            report("VMOD004", "cyclic module import detected at '" + canonical + "'", path);
            return;
        }

        const std::string currentName = declaredModule(program);
        ModuleRecord record{currentName, path, importsOf(program), exportedFunctionsOf(program), std::move(retainedAst)};
        if (!currentName.empty()) {
            const auto existing = names_.find(currentName);
            if (existing != names_.end() && existing->second != canonical) {
                report("VMOD005", "module name '" + currentName +
                    "' is provided by more than one source file", path);
            } else {
                names_[currentName] = canonical;
            }
        }
        result_.modules.push_back(record);

        for (const auto& imported : record.imports) {
            if (!validModuleName(imported)) {
                report("VMOD006", "invalid imported module name '" + imported + "'", path);
                continue;
            }
            if (std::find(options_.built_in_modules.begin(),
                          options_.built_in_modules.end(), imported) != options_.built_in_modules.end()) {
                if (!names_.contains(imported)) {
                    names_[imported] = "<builtin>";
                    result_.modules.push_back({imported, {}, {}, {}, {}});
                }
                continue;
            }
            const auto importedPath = locate(imported, path);
            if (importedPath.empty()) {
                report("VMOD007", "cannot find imported module '" + imported + "'", path);
                continue;
            }
            const std::string importedKey = importedPath.generic_string();
            if (active_.contains(importedKey)) {
                report("VMOD004", "cyclic import: module '" + imported +
                    "' reaches an active module", importedPath);
                continue;
            }
            if (visited_.contains(importedKey)) continue;

            std::ifstream input(importedPath, std::ios::binary);
            if (!input) {
                report("VMOD008", "cannot read imported module '" + imported + "'", importedPath);
                continue;
            }
            const std::string source((std::istreambuf_iterator<char>(input)),
                                     std::istreambuf_iterator<char>());
            frontend::BasicParser parser(frontend::Lexer(source).scan());
            auto parsed = parser.parse();
            if (!parsed.valid()) {
                const auto& diagnostic = parsed.diagnostics.front();
                result_.diagnostics.push_back({ "VMOD009",
                    "cannot parse imported module '" + imported + "': " + diagnostic.message,
                    importedPath, diagnostic.span.beginLine, diagnostic.span.beginColumn });
                continue;
            }
            const std::string actualName = declaredModule(parsed.program);
            if (actualName != imported) {
                report("VMOD010", "import requested '" + imported +
                    "' but source declares module '" + actualName + "'", importedPath);
                continue;
            }
            auto retainedProgram = std::make_shared<frontend::AstProgram>(std::move(parsed.program));
            visitImports(importedPath, *retainedProgram, depth + 1, std::move(retainedProgram));
        }

        active_.erase(canonical);
        visited_.insert(canonical);
    }

    ResolverOptions options_;
    Resolution result_;
    std::vector<std::filesystem::path> roots_;
    std::unordered_set<std::string> active_;
    std::unordered_set<std::string> visited_;
    std::unordered_map<std::string, std::string> names_;
};

} // namespace

Resolution resolveModules(const std::filesystem::path& entryPath,
                          const frontend::AstProgram& entryProgram,
                          ResolverOptions options) {
    return Resolver(std::move(options)).run(entryPath, entryProgram);
}

} // namespace volt::module
