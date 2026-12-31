#include "project_source.hpp"

#include "../frontend/lexer.hpp"

#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace volt::project {
namespace {
class Parser final {
public:
    explicit Parser(std::vector<frontend::Token> tokens) : tokens_(std::move(tokens)) {}

    MainSource run() {
        expect("@", "project @main declaration");
        expect("main", "@main declaration");
        expect("{", "'{' after @main");
        MainSource result;
        std::set<std::string> seenImports;
        bool sawExport = false;
        while (!take("}")) {
            if (is("<end>")) fail("VPRJ001", "unterminated @main block");
            if (take("import")) {
                std::string name = identifier("library name");
                while (take(".")) name += "." + identifier("qualified library name");
                expect(";", "';' after import");
                if (!seenImports.insert(name).second)
                    fail("VPRJ002", "duplicate import '" + name + "'");
                if (name != "volt_lang" && name != "volt.ai" &&
                    name != "volt.hardware" && name != "volt.game")
                    fail("VPRJ003", "unknown project library '" + name + "'");
                result.imports.push_back(std::move(name));
            } else if (take("export")) {
                if (sawExport) fail("VPRJ004", "duplicate export declaration");
                expect("at", "'at' after export");
                result.export_path = parseExportPath();
                sawExport = true;
                (void)take(";");
            } else {
                fail("VPRJ005", "unexpected @main directive '" + current().text + "'");
            }
        }
        if (!sawExport) fail("VPRJ006", "@main requires an 'export at' destination");
        for (const auto* required : {"volt_lang", "volt.ai", "volt.hardware", "volt.game"}) {
            if (!seenImports.contains(required))
                fail("VPRJ007", std::string("@main must import required library '") + required + "'");
        }

        expect("@", "project @code block");
        expect("code", "@code declaration");
        expect("{", "'{' after @code");
        while (!take("}")) {
            if (is("<end>")) fail("VPRJ008", "unterminated @code block");
            expect("print", "supported @code statement (print)");
            expect("(", "'(' after print");
            if (current().text.size() < 2 || current().text.front() != '"' ||
                current().text.back() != '"')
                fail("VPRJ009", "print currently requires a string literal");
            result.print_literals.push_back(current().text.substr(1, current().text.size() - 2));
            ++index_;
            expect(")", "')' after print string");
            (void)take(";");
        }
        if (result.print_literals.empty())
            fail("VPRJ010", "@code must contain at least one print statement");
        if (!is("<end>")) fail("VPRJ011", "unexpected tokens after @code block");
        return result;
    }

private:
    const frontend::Token& current() const { return tokens_.at(index_); }
    bool is(std::string_view value) const { return current().text == value; }
    bool take(std::string_view value) {
        if (!is(value)) return false;
        ++index_;
        return true;
    }
    void expect(std::string_view value, const char* what) {
        if (!take(value))
            fail("VPRJ012", std::string("expected ") + what + ", found '" + current().text + "'");
    }
    [[noreturn]] void fail(const char* code, const std::string& message) const {
        throw std::runtime_error(std::string(code) + ": " + message + " at line " +
            std::to_string(current().line) + ", column " + std::to_string(current().column));
    }
    std::string identifier(const char* what) {
        const auto& token = current();
        if (token.text.empty() ||
            !((token.text.front() >= 'a' && token.text.front() <= 'z') ||
              (token.text.front() >= 'A' && token.text.front() <= 'Z') ||
              token.text.front() == '_'))
            fail("VPRJ013", std::string("expected ") + what);
        ++index_;
        return token.text;
    }
    std::string parseExportPath() {
        std::string path;
        while (!is("}") && !is(";") && !is("<end>")) {
            const auto& token = current().text;
            if (token == "{" || token == "@" || token == "(" || token == ")")
                fail("VPRJ014", "invalid token in export path");
            path += token;
            ++index_;
        }
        if (path.empty() || path.find("..") != std::string::npos ||
            path.find('\0') != std::string::npos ||
            path.size() < 4 || path.substr(path.size() - 4) != ".xl")
            fail("VPRJ015", "export destination must be a safe .xl path");
        return path;
    }

    std::vector<frontend::Token> tokens_;
    std::size_t index_ = 0;
};
} // namespace

MainSource parseMainSource(std::string source) {
    frontend::Lexer lexer(std::move(source));
    Parser parser(lexer.scan());
    return parser.run();
}

} // namespace volt::project
