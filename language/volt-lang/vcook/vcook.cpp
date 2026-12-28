#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {
constexpr std::string_view version = "0.1.0-dev";

fs::path executableDir(const char* argv0) {
    std::error_code ec;
    const auto absolute = fs::absolute(argv0, ec);
    return ec ? fs::current_path() : absolute.parent_path();
}

std::string quote(const fs::path& path) {
    const std::string value = path.string();
    std::string result = "'";
    for (char c : value) {
        if (c == '\'') result += "'\\''";
        else result.push_back(c);
    }
    result.push_back('\'');
    return result;
}

int run(const fs::path& program, const std::vector<fs::path>& args) {
    std::string command = quote(program);
    for (const auto& arg : args) command += " " + quote(arg);
    const int status = std::system(command.c_str());
    if (status == -1) return 1;
    return (status >> 8) & 0xFF;
}

void usage(std::ostream& out) {
    out << "VCook " << version << " — Volt Lang build system\n"
        << "Usage:\n"
        << "  vcook init <project-name>\n"
        << "  vcook configure [project-dir]\n"
        << "  vcook build [project-dir]\n"
        << "  vcook test [project-dir]\n"
        << "  vcook clean [project-dir]\n"
        << "  vcook doctor\n"
        << "  vcook --version | --help\n";
}

bool validName(std::string_view name) {
    if (name.empty() || name == "." || name == "..") return false;
    for (unsigned char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

bool readManifest(const fs::path& root, std::map<std::string, std::string>& values,
                  std::string& error) {
    std::ifstream input(root / "volt.project");
    if (!input) { error = "cannot open volt.project"; return false; }
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;
        const auto equal = line.find('=', first);
        if (equal == std::string::npos) {
            error = "expected key = value at volt.project:" + std::to_string(lineNumber);
            return false;
        }
        auto keyEnd = line.find_last_not_of(" \t", equal - 1);
        if (keyEnd == std::string::npos || keyEnd < first) {
            error = "empty key at volt.project:" + std::to_string(lineNumber);
            return false;
        }
        std::string key = line.substr(first, keyEnd - first + 1);
        auto valueStart = line.find_first_not_of(" \t", equal + 1);
        if (valueStart == std::string::npos || line.back() != '"') {
            error = "value must be a quoted string at volt.project:" + std::to_string(lineNumber);
            return false;
        }
        auto valueEnd = line.find_last_not_of(" \t\r");
        if (line[valueStart] != '"' || valueEnd <= valueStart || line[valueEnd] != '"') {
            error = "value must be a quoted string at volt.project:" + std::to_string(lineNumber);
            return false;
        }
        std::string value = line.substr(valueStart + 1, valueEnd - valueStart - 1);
        if (!values.emplace(key, value).second) {
            error = "duplicate manifest key '" + key + "'";
            return false;
        }
    }
    if (!values.contains("name") || !values.contains("source")) {
        error = "volt.project requires name and source";
        return false;
    }
    if (!validName(values["name"])) {
        error = "project name may contain only letters, digits, '-' and '_'";
        return false;
    }
    const fs::path source(values["source"]);
    if (source.is_absolute()) {
        error = "source path must be relative to the project";
        return false;
    }
    if (source.extension() != ".xl") {
        error = "Volt source files must use .xl; .xgo is not supported";
        return false;
    }
    const fs::path normalized = source.lexically_normal();
    if (normalized.empty() || *normalized.begin() == "..") {
        error = "source path cannot escape the project directory";
        return false;
    }
    return true;
}

bool projectInfo(const fs::path& root, std::map<std::string, std::string>& values,
                 fs::path& source, std::string& error) {
    if (!readManifest(root, values, error)) return false;
    source = (root / values["source"]).lexically_normal();
    if (!fs::is_regular_file(source)) {
        error = "source file not found: " + source.string();
        return false;
    }
    return true;
}

int checkSource(const fs::path& checker, const fs::path& source) {
    if (!fs::is_regular_file(checker)) {
        std::cerr << "vcook: Volt checker not found: " << checker << '\n';
        return 1;
    }
    return run(checker, {source});
}

int configure(const fs::path& root, const fs::path& tools) {
    std::map<std::string, std::string> values;
    fs::path source;
    std::string error;
    if (!projectInfo(root, values, source, error)) {
        std::cerr << "vcook configure: " << error << '\n';
        return 1;
    }
    std::error_code ec;
    fs::create_directories(root / "build", ec);
    if (ec) {
        std::cerr << "vcook configure: cannot create build directory: " << ec.message() << '\n';
        return 1;
    }
    std::ofstream config(root / "build" / "vcook-config.txt", std::ios::trunc);
    config << "vcook_version=" << version << '\n'
           << "project=" << values["name"] << '\n'
           << "source=" << values["source"] << '\n'
           << "target=rv64-gravity\n"
           << "compiler=" << (tools / "volt-compiler").string() << '\n';
    if (!config) {
        std::cerr << "vcook configure: failed to write build/vcook-config.txt\n";
        return 1;
    }
    std::cout << "VCook configure: PASS\n"
              << "  Project: " << values["name"] << '\n'
              << "  Source: " << values["source"] << '\n'
              << "  Target: RV64 / Gravity Kernel ABI v1\n";
    return 0;
}

int build(const fs::path& root, const fs::path& tools) {
    std::map<std::string, std::string> values;
    fs::path source;
    std::string error;
    if (!projectInfo(root, values, source, error)) {
        std::cerr << "vcook build: " << error << '\n';
        return 1;
    }
    const fs::path checker = tools / "volt-check";
    const fs::path compiler = tools / "volt-compiler";
    if (!fs::is_regular_file(compiler)) {
        std::cerr << "vcook build: Volt Compiler not found: " << compiler << '\n';
        return 1;
    }
    std::error_code ec;
    fs::create_directories(root / "build", ec);
    if (ec) {
        std::cerr << "vcook build: cannot create build directory: " << ec.message() << '\n';
        return 1;
    }
    if (checkSource(checker, source) != 0) {
        std::cerr << "vcook build: source validation failed; code generation stopped\n";
        return 1;
    }
    const fs::path output = root / "build" / (values["name"] + ".exl");
    if (run(compiler, {source, output}) != 0) {
        std::cerr << "vcook build: Volt Compiler failed\n";
        return 1;
    }
    std::cout << "VCook build: PASS\n  Output: " << output << '\n';
    return 0;
}

int test(const fs::path& root, const fs::path& tools) {
    std::map<std::string, std::string> values;
    fs::path source;
    std::string error;
    if (!projectInfo(root, values, source, error)) {
        std::cerr << "vcook test: " << error << '\n';
        return 1;
    }
    const fs::path testDir = root / values.contains("tests") ? fs::path(values["tests"]) : fs::path("tests");
    const fs::path resolvedTests = (root / testDir).lexically_normal();
    if (!fs::is_directory(resolvedTests)) {
        std::cerr << "vcook test: tests directory not found: " << resolvedTests << '\n';
        return 1;
    }
    std::size_t count = 0;
    for (const auto& entry : fs::directory_iterator(resolvedTests)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".xl") continue;
        ++count;
        std::cout << "[TEST] " << entry.path().filename().string() << '\n';
        if (checkSource(tools / "volt-check", entry.path()) != 0) {
            std::cerr << "[FAIL] " << entry.path().filename().string() << '\n';
            return 1;
        }
        std::cout << "[PASS] " << entry.path().filename().string() << '\n';
    }
    if (count == 0) {
        std::cerr << "vcook test: no .xl test sources found\n";
        return 1;
    }
    std::cout << "VCook test: PASS (" << count << " source test(s))\n";
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "VCook " << version << " (Volt Lang build system)\n";
        return 0;
    }
    if (argc == 2 && (std::string_view(argv[1]) == "--help" ||
                      std::string_view(argv[1]) == "help")) {
        usage(std::cout);
        return 0;
    }
    if (argc < 2) { usage(std::cerr); return 2; }

    const std::string_view command(argv[1]);
    const fs::path tools = executableDir(argv[0]);
    const fs::path cwd = fs::current_path();

    if (command == "init") {
        if (argc != 3 || !validName(argv[2])) { usage(std::cerr); return 2; }
        const fs::path root = (cwd / argv[2]).lexically_normal();
        if (root.parent_path() != cwd || fs::exists(root)) {
            std::cerr << "vcook init: destination exists or is outside the current directory\n";
            return 1;
        }
        std::error_code ec;
        fs::create_directories(root / "src", ec);
        if (!ec) fs::create_directories(root / "tests", ec);
        if (ec) {
            std::cerr << "vcook init: " << ec.message() << '\n';
            return 1;
        }
        std::ofstream manifest(root / "volt.project");
        manifest << "name = \"" << argv[2] << "\"\n"
                 << "source = \"src/main.xl\"\n"
                 << "tests = \"tests\"\n";
        std::ofstream mainSource(root / "src" / "main.xl");
        mainSource << "@main\n";
        std::ofstream testSource(root / "tests" / "smoke_test.xl");
        testSource << "@main\n";
        if (!manifest || !mainSource || !testSource) {
            std::cerr << "vcook init: failed to write project files\n";
            return 1;
        }
        std::cout << "VCook: created Volt project " << root << '\n';
        return 0;
    }

    if (command == "doctor") {
        const std::vector<std::string> names{"volt-compiler", "volt-check", "volt-game-check"};
        bool ok = true;
        for (const auto& name : names) {
            const bool found = fs::is_regular_file(tools / name);
            std::cout << (found ? "[OK] " : "[MISSING] ") << name << '\n';
            ok = ok && found;
        }
        std::cout << "Host: " << (fs::is_directory("/proc") ? "Linux" : "non-Linux") << '\n';
        return ok ? 0 : 1;
    }

    fs::path root = cwd;
    if (argc == 3) root = fs::absolute(argv[2]).lexically_normal();
    else if (argc != 2) { usage(std::cerr); return 2; }

    if (command == "configure") return configure(root, tools);
    if (command == "build") return build(root, tools);
    if (command == "test") return test(root, tools);
    if (command == "clean") {
        std::map<std::string, std::string> values;
        fs::path source;
        std::string error;
        if (!projectInfo(root, values, source, error)) {
            std::cerr << "vcook clean: " << error << '\n';
            return 1;
        }
        std::error_code ec;
        fs::remove_all(root / "build", ec);
        if (ec) {
            std::cerr << "vcook clean: " << ec.message() << '\n';
            return 1;
        }
        std::cout << "VCook clean: PASS\n";
        return 0;
    }
    usage(std::cerr);
    return 2;
}
