#include "project_source.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: volt-project-check <main.vl>\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        std::cerr << "volt-project-check: cannot open source file: " << argv[1] << '\n';
        return 1;
    }
    const std::string source((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
    try {
        const auto parsed = volt::project::parseMainSource(source);
        std::cout << "Volt project source: PASS ("
                  << parsed.imports.size() << " imports, "
                  << parsed.print_literals.size() << " print statement(s))\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "volt-project-check: " << error.what() << '\n';
        return 1;
    }
}
