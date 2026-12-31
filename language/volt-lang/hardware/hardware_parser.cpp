#include "hardware_parser.hpp"

#include "../frontend/lexer.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace volt::hardware {
namespace {
using frontend::Token;

class Parser final {
public:
    Parser(std::vector<Token> tokens, std::string sourceName)
        : tokens_(std::move(tokens)), sourceName_(std::move(sourceName)) {}

    Program run() {
        Program program;
        program.source_name = sourceName_;
        while (!is("<end>")) {
            if (take("import")) {
                expect("volt_hardware", "Hardware import");
                if (program.imports_hardware)
                    fail("VHW001", "duplicate import volt_hardware");
                program.imports_hardware = true;
                (void)take(";");
            } else if (take("include")) {
                parseIncludes(program);
            } else if (take("make")) {
                program.components.push_back(parseComponent());
            } else if (take("chip")) {
                program.chips.push_back(parseChip());
            } else {
                fail("VHW002", "unexpected top-level declaration '" + current().text + "'");
            }
        }
        return program;
    }

private:
    const Token& current() const { return tokens_.at(index_); }
    bool is(std::string_view value) const { return current().text == value; }
    bool take(std::string_view value) {
        if (!is(value)) return false;
        ++index_;
        return true;
    }
    void expect(std::string_view value, const char* what) {
        if (!take(value))
            fail("VHW003", std::string("expected ") + what + ", found '" + current().text + "'");
    }
    [[noreturn]] void fail(const char* code, const std::string& message) const {
        throw std::runtime_error(std::string(code) + ": " + message + " at line " +
            std::to_string(current().line) + ", column " + std::to_string(current().column));
    }
    std::string identifier(const char* what) {
        const auto& token = current();
        if (token.text.empty() ||
            !(std::isalpha(static_cast<unsigned char>(token.text.front())) || token.text.front() == '_'))
            fail("VHW004", std::string("expected ") + what);
        ++index_;
        return token.text;
    }
    std::string measure(const char* what, std::string_view suffix) {
        const std::string value = current().text;
        std::size_t digits = 0;
        while (digits < value.size() &&
               std::isdigit(static_cast<unsigned char>(value[digits]))) ++digits;
        if (digits == 0 || value.substr(digits) != suffix)
            fail("VHW005", std::string("expected ") + what + " with unit " + std::string(suffix));
        ++index_;
        return value;
    }
    std::string filename() {
        std::string name = identifier("included .vl file name");
        expect(".", "'.' before the Hardware file extension");
        expect("vl", "'.vl' file extension");
        return name + ".vl";
    }
    void parseIncludes(Program& program) {
        expect("{", "'{' after include");
        if (is("}")) fail("VHW006", "include block cannot be empty");
        while (!take("}")) {
            if (is("<end>")) fail("VHW007", "unterminated include block");
            program.includes.push_back(filename());
        }
        (void)take(";");
    }
    Component parseComponent() {
        Component component;
        component.name = identifier("component name");
        expect("{", "'{' after component name");
        std::unordered_set<std::string> seen;
        while (!take("}")) {
            if (is("<end>")) fail("VHW008", "unterminated component declaration");
            const std::string key = identifier("component property");
            if (!seen.insert(key).second)
                fail("VHW009", "duplicate component property '" + key + "'");
            expect(":", "':' after component property");
            if (key == "type") {
                component.type = identifier("component type");
                if (component.type != "RAM" && component.type != "STORAGE")
                    fail("VHW010", "unsupported component type '" + component.type + "'");
            } else if (key == "Capacity") {
                const auto& token = current();
                const std::string value = token.text;
                std::size_t digits = 0;
                while (digits < value.size() &&
                       std::isdigit(static_cast<unsigned char>(value[digits]))) ++digits;
                const std::string unit = value.substr(digits);
                if (digits == 0 || (unit != "GB" && unit != "TB"))
                    fail("VHW011", "Capacity must use the preserved GB or TB unit");
                component.capacity = value;
                ++index_;
                if (take("{")) {
                    expect("1", "storage formula bit count");
                    expect("-", "'-' in storage formula");
                    expect("bit", "'bit' in storage formula");
                    expect("storage", "'storage' in storage formula");
                    expect("=", "'=' in storage formula");
                    expect("multiply", "'multiply' in storage formula");
                    component.storage_formula = measure("storage multiplier", "T");
                    expect("}", "'}' after storage formula");
                }
            } else if (key == "width") {
                component.width = measure("width", "bit");
            } else if (key == "clock") {
                component.clock = measure("clock", "GHz");
            } else {
                fail("VHW012", "unknown component property '" + key + "'");
            }
        }
        if (component.type.empty() || component.capacity.empty())
            fail("VHW013", "component requires type and Capacity");
        if (component.type == "RAM" &&
            (component.width.empty() || component.clock.empty() || !component.storage_formula.empty()))
            fail("VHW014", "RAM requires width and clock and cannot use the STORAGE formula");
        if (component.type == "STORAGE" &&
            (component.storage_formula.empty() || !component.width.empty() || !component.clock.empty()))
            fail("VHW015", "STORAGE requires its preserved capacity formula and has no RAM width/clock fields");
        return component;
    }
    Chip parseChip() {
        Chip chip;
        chip.name = identifier("chip name");
        expect("{", "'{' after chip name");
        bool sawType = false;
        while (!take("}")) {
            if (is("<end>")) fail("VHW016", "unterminated chip declaration");
            const std::string key = identifier("chip property");
            if (key == "type") {
                if (sawType) fail("VHW017", "duplicate chip type");
                expect(":", "':' after chip type");
                expect("CHIP", "CHIP type");
                sawType = true;
            } else if (key == "use") {
                chip.uses.push_back(identifier("component name after use"));
            } else {
                fail("VHW018", "unknown chip property '" + key + "'");
            }
            (void)take(";");
        }
        if (!sawType) fail("VHW019", "chip declaration requires type: CHIP");
        return chip;
    }

    std::vector<Token> tokens_;
    std::string sourceName_;
    std::size_t index_ = 0;
};

void report(Validation& out, const char* code, const std::string& message) {
    out.diagnostics.push_back({code, message});
}
} // namespace

Program parse(std::string source, std::string sourceName) {
    if (sourceName.empty()) throw std::invalid_argument("VHW021: source name cannot be empty");
    frontend::Lexer lexer(std::move(source));
    Parser parser(lexer.scan(), std::move(sourceName));
    return parser.run();
}

Validation validate(const std::vector<Program>& programs) {
    Validation out;
    if (programs.empty()) {
        report(out, "VHW022", "at least one Hardware source unit is required");
        return out;
    }

    bool imported = false;
    std::unordered_set<std::string> sourceNames;
    std::unordered_set<std::string> includedNames;
    std::unordered_map<std::string, const Component*> components;
    std::unordered_set<std::string> chipNames;

    for (const auto& program : programs) {
        imported = imported || program.imports_hardware;
        if (!sourceNames.insert(program.source_name).second)
            report(out, "VHW023", "duplicate source unit '" + program.source_name + "'");
        std::unordered_set<std::string> localIncludes;
        for (const auto& include : program.includes) {
            if (!localIncludes.insert(include).second)
                report(out, "VHW024", "duplicate include '" + include + "' in '" + program.source_name + "'");
            includedNames.insert(include);
        }
        for (const auto& component : program.components) {
            if (!components.emplace(component.name, &component).second)
                report(out, "VHW025", "duplicate component declaration '" + component.name + "'");
        }
        for (const auto& chip : program.chips) {
            if (!chipNames.insert(chip.name).second)
                report(out, "VHW026", "duplicate chip declaration '" + chip.name + "'");
        }
    }

    if (!imported)
        report(out, "VHW027", "Hardware source set must import volt_hardware");
    for (const auto& include : includedNames) {
        if (!sourceNames.contains(include))
            report(out, "VHW028", "included Hardware source '" + include + "' was not supplied");
    }
    for (const auto& program : programs) {
        for (const auto& chip : program.chips) {
            std::unordered_set<std::string> uses;
            for (const auto& name : chip.uses) {
                if (!uses.insert(name).second)
                    report(out, "VHW029", "chip '" + chip.name + "' uses component '" + name + "' more than once");
                if (!components.contains(name))
                    report(out, "VHW030", "chip '" + chip.name + "' uses undeclared component '" + name + "'");
            }
        }
    }
    return out;
}

} // namespace volt::hardware
