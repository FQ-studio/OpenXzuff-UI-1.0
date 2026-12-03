#include "gravity/ai/gail.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {
bool read_file(const std::string& path, std::string& source) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::ostringstream buffer;
    buffer << input.rdbuf();
    source = buffer.str();
    return input.good() || input.eof();
}
void usage() {
    std::cout
        << "Gravity AI GAIL compiler/runtime (C++20)\n"
        << "Usage:\n"
        << "  gravity-gail check <program.gxk>\n"
        << "  gravity-gail run <program.gxk> [expression]\n"
        << "  gravity-gail --help\n\n"
        << "When no expression is supplied, run starts an interactive REPL.\n"
        << "Supported executable language subset: declared integer arithmetic (+, -, *, /, ÷),\n"
        << "parentheses, signed 64-bit values and deterministic sentence templates.\n";
}
}

int main(int argc, char** argv) {
    if (argc < 2 || std::string(argv[1]) == "--help" ||
        std::string(argv[1]) == "-h") {
        usage();
        return argc < 2 ? 2 : 0;
    }
    const std::string command = argv[1];
    if (command != "check" && command != "run") {
        std::cerr << "error: expected 'check' or 'run'\n";
        usage();
        return 2;
    }
    if (argc < 3) {
        std::cerr << "error: missing .gxk source path\n";
        return 2;
    }
    std::string source;
    if (!read_file(argv[2], source)) {
        std::cerr << "error: cannot read source file: " << argv[2] << '\n';
        return 2;
    }
    gravity::ai::GailRuntime runtime;
    std::string error;
    if (!runtime.load(source, &error)) {
        std::cerr << argv[2] << ": GAIL compile error: " << error << '\n';
        return 1;
    }
    if (command == "check") {
        std::cout << argv[2] << ": GAIL program is valid\n";
        return 0;
    }
    if (argc >= 4) {
        const auto result = runtime.ask(argv[3]);
        if (!result.ok) {
            std::cerr << "runtime error: " << result.error << '\n';
            return 1;
        }
        std::cout << result.sentence << '\n';
        return 0;
    }
    std::cout << "Gravity AI GAIL interactive mode. Type 'exit' to quit.\n";
    std::string line;
    while (std::cout << "gail> " && std::getline(std::cin, line)) {
        if (line == "exit" || line == "quit") break;
        if (line.empty()) continue;
        const auto result = runtime.ask(line);
        if (!result.ok) std::cout << "error: " << result.error << '\n';
        else std::cout << result.sentence << '\n';
    }
    return 0;
}
