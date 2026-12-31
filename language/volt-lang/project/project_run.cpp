#include "project_source.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: volt-project-run <main.vl>\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        std::cerr << "volt-project-run: cannot open source file: " << argv[1] << '\n';
        return 1;
    }
    const std::string source((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
    try {
        const auto program = volt::project::parseMainSource(source);
        for (const auto& value : program.print_literals)
            std::cout << value << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "volt-project-run: " << error.what() << '\n';
        return 1;
    }
}
