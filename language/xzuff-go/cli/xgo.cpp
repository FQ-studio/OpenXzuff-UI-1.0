#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {
fs::path executableDir(const char* argv0) {
    std::error_code ec;
    const fs::path p = fs::absolute(argv0, ec);
    return ec ? fs::current_path() : p.parent_path();
}

// Quote one argument for the POSIX shell used by the current Linux CI target.
std::string shellQuote(const fs::path& path) {
    const std::string value = path.string();
    std::string quoted = "'";
    for (char c : value) {
        if (c == '\'') quoted += "'\\''";
        else quoted.push_back(c);
    }
    quoted.push_back('\'');
    return quoted;
}

int invoke(const fs::path& executable, const std::vector<fs::path>& args) {
    std::string command = shellQuote(executable);
    for (const auto& arg : args) command += " " + shellQuote(arg);
    const int result = std::system(command.c_str());
    if (result == -1) return 1;
    // POSIX system() encodes the child exit status; normalize it for callers.
    return (result >> 8) & 0xFF;
}

bool validName(std::string_view name) {
    if (name.empty() || name == "." || name == ".." ||
        name.front() == ' ' || name.back() == ' ') return false;
    for (unsigned char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ')) return false;
    }
    return true;
}

fs::path projectSource(const fs::path& root) {
    const fs::path accepted = root / "src" / "main.vl";
    if (fs::is_regular_file(accepted)) return accepted;
    const fs::path modern = root / "src" / "main.xl";
    if (fs::is_regular_file(modern)) return modern;
    return {};
}

bool hasProject(const fs::path& root) {
    return fs::is_regular_file(root / "volt.project") && !projectSource(root).empty();
}

bool isGameSource(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    std::size_t i = 0;
    const auto skipTrivia = [&]() {
        while (i < source.size()) {
            if (source[i] == ' ' || source[i] == '\t' || source[i] == '\r' || source[i] == '\n') { ++i; continue; }
            if (i + 1 < source.size() && source[i] == '/' && source[i + 1] == '/') {
                i += 2;
                while (i < source.size() && source[i] != '\n') ++i;
                continue;
            }
            if (i + 1 < source.size() && source[i] == '/' && source[i + 1] == '*') {
                i += 2;
                while (i + 1 < source.size() && !(source[i] == '*' && source[i + 1] == '/')) ++i;
                if (i + 1 < source.size()) i += 2;
                continue;
            }
            break;
        }
    };
    while (i < source.size()) {
        skipTrivia();
        const std::size_t start = i;
        while (i < source.size() && ((source[i] >= 'a' && source[i] <= 'z') ||
               (source[i] >= 'A' && source[i] <= 'Z') || source[i] == '_')) ++i;
        if (start == i) return false;
        const std::string word = source.substr(start, i - start);
        if (word == "game") return true;
        if (word != "module" && word != "import") return false;
        while (i < source.size() && source[i] != ';') ++i;
        if (i == source.size()) return false;
        ++i;
    }
    return false;
}

int checkSource(const fs::path& source, const fs::path& checker,
                const fs::path& gameChecker, const fs::path& projectChecker) {
    if (source.extension() == ".vl") {
        if (!fs::is_regular_file(projectChecker)) {
            std::cerr << "volt: project source checker executable not found: " << projectChecker << '\n';
            return 1;
        }
        return invoke(projectChecker, {source});
    }
    if (isGameSource(source)) {
        if (!fs::is_regular_file(gameChecker)) {
            std::cerr << "volt: Game checker executable not found: " << gameChecker << '\n';
            return 1;
        }
        return invoke(gameChecker, {source});
    }
    return invoke(checker, {source});
}

int usage(bool toError = true) {
    auto& out = toError ? std::cerr : std::cout;
    out << "Volt Lang CLI\n"
        << "  volt create project named \"My Project\"\n"
        << "  volt create <nama_projek>  (legacy .xl project form)\n"
        << "  volt check\n"
        << "  volt run\n"
        << "  volt build\n"
        << "  volt game check [file.xl]\n"
        << "  volt delete <nama_projek>\n";
    return toError ? 2 : 0;
}

int requireProject(const fs::path& root, std::string_view command) {
    if (hasProject(root)) return 0;
    std::cerr << "volt " << command
              << ": current directory is not a Volt Lang project "
                 "(expected volt.project and src/main.vl or src/main.xl)\n";
    return 1;
}
}

int main(int argc, char** argv) {
    if (argc == 2 && (std::string_view(argv[1]) == "--help" ||
                      std::string_view(argv[1]) == "help")) return usage(false);
    if (argc < 2) return usage();

    const std::string_view command(argv[1]);
    const fs::path tools = executableDir(argv[0]);
    const fs::path checker = tools / "volt-check";
    const fs::path compiler = tools / "volt-compiler";
    const fs::path gameChecker = tools / "volt-game-check";
    const fs::path projectChecker = tools / "volt-project-check";
    const fs::path projectRunner = tools / "volt-project-run";
    const fs::path root = fs::current_path();

    if (command == "game") {
        if (argc < 3 || argc > 4 || std::string_view(argv[2]) != "check") return usage();
        if (!fs::is_regular_file(gameChecker)) {
            std::cerr << "volt game check: Game checker executable not found: " << gameChecker << '\n';
            return 1;
        }
        fs::path source;
        if (argc == 4) {
            source = fs::path(argv[3]);
        } else {
            if (requireProject(root, "game check") != 0) return 1;
            source = projectSource(root);
        }
        if (!fs::is_regular_file(source)) {
            std::cerr << "volt game check: source file not found: " << source << '\n';
            return 1;
        }
        return invoke(gameChecker, {source});
    }

    if (command == "create") {
        const bool acceptedForm = argc == 5 &&
            std::string_view(argv[2]) == "project" &&
            std::string_view(argv[3]) == "named" && validName(argv[4]);
        const bool legacyForm = argc == 3 && validName(argv[2]);
        if (!acceptedForm && !legacyForm) return usage();
        const std::string name = acceptedForm ? argv[4] : argv[2];
        const fs::path target = (root / name).lexically_normal();
        if (target.parent_path() != root) {
            std::cerr << "volt create: project must be created directly inside the current directory\n";
            return 1;
        }
        if (fs::exists(target)) {
            std::cerr << "volt create: project already exists: " << target << '\n';
            return 1;
        }

        std::error_code ec;
        fs::create_directories(target / "src", ec);
        if (!ec) fs::create_directories(target / "tests", ec);
        if (ec) {
            std::cerr << "volt create: cannot create project: " << ec.message() << '\n';
            return 1;
        }
        const std::string sourcePath = acceptedForm ? "src/main.vl" : "src/main.xl";
        {
            std::ofstream manifest(target / "volt.project");
            manifest << "name = \"" << name << "\"\n"
                     << "source = \"" << sourcePath << "\"\n"
                     << "tests = \"tests\"\n";
            if (!manifest) {
                std::cerr << "volt create: failed writing project manifest\n";
                return 1;
            }
        }
        if (acceptedForm) {
            std::string exportName;
            for (char ch : name) exportName.push_back(ch == ' ' ? '_' : ch);
            const std::string templateSource =
                "@main {\n"
                "    import volt_lang;\n"
                "    import volt.ai;\n"
                "    import volt.hardware;\n"
                "    import volt.game;\n"
                "    export at storage/emulated/0/volt_lang/project/" + exportName + ".xl\n"
                "}\n"
                "@code {\n"
                "    print(\"Hello World\")\n"
                "}\n";
            {
                std::ofstream source(target / "src" / "main.vl");
                source << templateSource;
                if (!source) {
                    std::cerr << "volt create: failed writing main.vl\n";
                    return 1;
                }
            }
            {
                std::ofstream test(target / "tests" / "smoke_test.vl");
                test << templateSource;
                if (!test) {
                    std::cerr << "volt create: failed writing project smoke test\n";
                    return 1;
                }
            }
        } else {
            {
                std::ofstream source(target / "src" / "main.xl");
                source << "@main\n";
                if (!source) {
                    std::cerr << "volt create: failed writing starter source\n";
                    return 1;
                }
            }
            {
                std::ofstream test(target / "tests" / "smoke_test.xl");
                test << "// Source smoke test; this milestone checks syntax only.\n"
                     << "@main\n";
                if (!test) {
                    std::cerr << "volt create: failed writing smoke test\n";
                    return 1;
                }
            }
        }
        std::cout << "Created Volt Lang project: " << target << '\n';
        return 0;
    }

    if (command == "check") {
        if (argc != 2) return usage();
        if (requireProject(root, command) != 0) return 1;
        const fs::path source = projectSource(root);
        if (source.extension() == ".vl" && !fs::is_regular_file(projectChecker)) {
            std::cerr << "volt check: project source checker executable not found in " << tools << '\n';
            return 1;
        }
        if (source.extension() != ".vl" && !fs::is_regular_file(checker) &&
            !(isGameSource(source) && fs::is_regular_file(gameChecker))) {
            std::cerr << "volt check: no suitable source checker executable found in " << tools << '\n';
            return 1;
        }
        const bool gameSource = isGameSource(source);
        std::cout << (source.extension() == ".vl" ? "Volt Project Source Checker: checking src/main.vl\n" :
                      gameSource ? "Volt Lang Game Checker: checking src/main.xl\n"
                                 : "Coder Checker: checking src/main.xl\n");
        const int result = checkSource(source, checker, gameChecker, projectChecker);
        if (result != 0) {
            std::cerr << "volt check: FAIL (checker exit " << result << ")\n";
            return result == 2 ? 1 : result;
        }
        std::cout << "volt check: PASS\n";
        return 0;
    }

    if (command == "build") {
        if (argc != 2) return usage();
        if (requireProject(root, command) != 0) return 1;
        const fs::path source = projectSource(root);
        if (source.extension() == ".vl") {
            if (checkSource(source, checker, gameChecker, projectChecker) != 0) {
                std::cerr << "volt build: stopped because project source validation failed\n";
                return 1;
            }
            std::cerr << "volt build: main.vl project syntax is valid, but @code native .exl code generation is not implemented yet\n";
            return 1;
        }
        if (!fs::is_regular_file(checker) || !fs::is_regular_file(compiler)) {
            std::cerr << "volt build: compiler or Coder Checker executable is missing from " << tools << '\n';
            return 1;
        }
        std::cout << "volt build: running the matching source checker first\n";
        if (checkSource(source, checker, gameChecker, projectChecker) != 0) {
            std::cerr << "volt build: stopped because source validation failed\n";
            return 1;
        }
        if (isGameSource(source)) {
            std::cerr << "volt build: Game source validation passed, but Game .exl code generation is not implemented yet\n";
            return 1;
        }
        const fs::path output = root / "build" / (root.filename().string() + ".exl");
        std::error_code ec;
        fs::create_directories(output.parent_path(), ec);
        if (ec) {
            std::cerr << "volt build: cannot create build directory: " << ec.message() << '\n';
            return 1;
        }
        if (invoke(compiler, {projectSource(root), output}) != 0) {
            std::cerr << "volt build: compiler failed\n";
            return 1;
        }
        std::cout << "volt build: PASS (" << output << ")\n";
        return 0;
    }

    if (command == "run") {
        if (argc != 2) return usage();
        if (requireProject(root, command) != 0) return 1;
        if (!fs::is_regular_file(checker) && !fs::is_regular_file(projectChecker)) {
            std::cerr << "volt run: no source checker executable is available\n";
            return 1;
        }
        const fs::path source = projectSource(root);
        const fs::path tests = root / "tests";
        if (!fs::is_directory(tests)) {
            std::cerr << "volt run: tests directory not found\n";
            return 1;
        }
        std::size_t count = 0;
        for (const auto& entry : fs::directory_iterator(tests)) {
            if (!entry.is_regular_file() ||
                (entry.path().extension() != ".xl" && entry.path().extension() != ".vl")) continue;
            ++count;
            std::cout << "[TEST] " << entry.path().filename().string() << '\n';
            const int result = checkSource(entry.path(), checker, gameChecker, projectChecker);
            if (result != 0) {
                std::cerr << "[FAIL] " << entry.path().filename().string()
                          << " (checker exit " << result << ")\n";
                return 1;
            }
            std::cout << "[PASS] " << entry.path().filename().string() << '\n';
        }
        if (count == 0) {
            std::cerr << "volt run: no .xl or .vl test files found in tests/\n";
            return 1;
        }
        if (source.extension() == ".vl") {
            if (!fs::is_regular_file(projectRunner)) {
                std::cerr << "volt run: project runner executable not found: " << projectRunner << '\n';
                return 1;
            }
            std::cout << "volt run: executing the supported @code print statements\n";
            if (invoke(projectRunner, {source}) != 0) {
                std::cerr << "volt run: project runner failed\n";
                return 1;
            }
        }
        std::cout << "volt run: PASS (" << count
                  << " source smoke test(s)); native .exl build was not performed\n";
        return 0;
    }

    if (command == "delete") {
        if (argc != 3 || !validName(argv[2])) return usage();
        const fs::path target = (root / argv[2]).lexically_normal();
        if (target.parent_path() != root || !hasProject(target)) {
            std::cerr << "volt delete: target is not a project directly inside the current directory\n";
            return 1;
        }
        std::cout << "Delete project '" << target.filename().string() << "' at "
                  << target << "? Type DELETE to confirm: " << std::flush;
        std::string answer;
        if (!std::getline(std::cin, answer) || answer != "DELETE") {
            std::cout << "volt delete: cancelled\n";
            return 1;
        }
        std::error_code ec;
        fs::remove_all(target, ec);
        if (ec) {
            std::cerr << "volt delete: failed: " << ec.message() << '\n';
            return 1;
        }
        std::cout << "volt delete: project deleted\n";
        return 0;
    }

    return usage();
}
