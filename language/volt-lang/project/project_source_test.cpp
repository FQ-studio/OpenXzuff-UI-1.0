#include "project_source.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
const std::string validSource =
    "@main {\n"
    "  import volt_lang;\n"
    "  import volt.ai;\n"
    "  import volt.hardware;\n"
    "  import volt.game;\n"
    "  export at storage/emulated/0/volt_lang/project/nama_project.xl\n"
    "}\n"
    "@code { print(\"Hello World\") }\n";
}
int main() {
    try {
        const auto parsed = volt::project::parseMainSource(validSource);
        require(parsed.imports.size() == 4, "all four accepted imports must be retained");
        require(parsed.imports[0] == "volt_lang" &&
                parsed.imports[1] == "volt.ai" &&
                parsed.imports[2] == "volt.hardware" &&
                parsed.imports[3] == "volt.game",
                "accepted import spelling and order must be preserved");
        require(parsed.export_path ==
                "storage/emulated/0/volt_lang/project/nama_project.xl",
                "export path must be preserved exactly");
        require(parsed.print_literals.size() == 1 &&
                parsed.print_literals.front() == "Hello World",
                "@code print string must be parsed");

        const auto escaped = volt::project::parseMainSource(
            R"VOLT(@main {
              import volt_lang;
              import volt.ai;
              import volt.hardware;
              import volt.game;
              export at app.xl
            }
            @code { print("line\nnext\t\"quoted\"\\tail") }
            )VOLT");
        require(escaped.print_literals.size() == 1,
                "escaped print literal must produce exactly one value");
        require(escaped.print_literals.front() == "line\nnext\t\"quoted\"\\tail",
                "newline, tab, quote and backslash escapes must decode consistently");

        bool rejected = false;
        try {
            (void)volt::project::parseMainSource(
                "@main { import volt_lang; export at ../escape.xl } "
                "@code { print(\"bad\") }");
        } catch (const std::exception&) { rejected = true; }
        require(rejected, "parent-directory export path must be rejected");

        rejected = false;
        try {
            (void)volt::project::parseMainSource(
                "@main { import volt_lang; export at app.xl } "
                "@code { print(42) }");
        } catch (const std::exception&) { rejected = true; }
        require(rejected, "non-string print argument must be rejected");

        rejected = false;
        try {
            (void)volt::project::parseMainSource(
                "@main { import volt_lang; export at app.xl } "
                "@code { print(\"ok\") }");
        } catch (const std::exception&) { rejected = true; }
        require(rejected, "required AI, Hardware and Game library imports must be present");
    } catch (const std::exception& error) {
        std::cerr << "Volt project source parser failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt project main.vl syntax parser: PASS\n";
    return 0;
}
