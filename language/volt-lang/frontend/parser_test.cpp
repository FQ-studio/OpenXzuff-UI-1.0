#include "ast_validation.hpp"
#include "parser.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace {
int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}
volt::frontend::ParseResult parse(std::string source) {
    volt::frontend::Lexer lexer(std::move(source));
    volt::frontend::BasicParser parser(lexer.scan());
    return parser.parse();
}
}
int main() {
    using namespace volt::frontend;
    auto valid = parse(R"(module Demo.Calculator;
import System.Console;
import Math.Basic as Math;
constant limit: i32 = 10;
function add(left: i32, right: i32) returns i32 {
    return left + right;
}
@main {
    constant answer: i32 = add(20, 22);
    variable current: i32 = answer;
    if current >= limit {
        Console.write("ready");
    } else {
        current = current + 1;
    }
    while current < 50 {
        current = current + 1;
    }
    return current;
}
)");
    if (!valid.valid()) return fail("valid Volt Basic module parses");
    if (valid.program.root->children.size() != 6)
        return fail("top-level module, imports, declaration, function and main nodes");
    const AstNode* function = nullptr;
    const AstNode* main = nullptr;
    for (const auto& child : valid.program.root->children) {
        if (child->kind == AstKind::FunctionDecl) function = child.get();
        if (child->kind == AstKind::MainDecl) main = child.get();
    }
    if (function == nullptr || function->value != "add")
        return fail("function declaration node");
    if (function->children.size() != 4 ||
        function->children[0]->kind != AstKind::ParameterDecl ||
        function->children[1]->kind != AstKind::ParameterDecl ||
        function->children[2]->kind != AstKind::TypeExpr ||
        function->children[3]->kind != AstKind::BlockStmt)
        return fail("function parameters, return type and body structure");
    if (main == nullptr || main->children.size() != 1)
        return fail("@main declaration and body");
    const auto validation = validateAst(valid.program);
    if (!validation.valid()) return fail("parsed AST passes structural validation");

    auto malformed = parse("@main { constant answer: i32 = 1 return answer; }");
    if (malformed.valid() || malformed.diagnostics.empty() ||
        malformed.diagnostics.front().code != "VPARSE001")
        return fail("missing semicolon produces a stable parser diagnostic");

    auto malformedFunction = parse("function add(left i32) returns i32 { return 1; }");
    if (malformedFunction.valid()) return fail("malformed function parameter is rejected");

    auto precedence = parse("@main { return 1 + 2 * 3; }");
    if (!precedence.valid()) return fail("operator precedence expression parses");
    const auto& mainBlock = *precedence.program.root->children[0]->children[0];
    const auto& returnNode = *mainBlock.children[0];
    const auto& add = *returnNode.children[0];
    if (add.kind != AstKind::BinaryExpr || add.value != "+" ||
        add.children[1]->kind != AstKind::BinaryExpr || add.children[1]->value != "*")
        return fail("multiplication binds more tightly than addition");

    auto loopControl = parse(R"(@main {
    while true {
        if false { break; }
        continue;
    }
    return 0;
})");
    if (!loopControl.valid()) return fail("break and continue statements parse inside loop blocks");
    const auto& loopBlock = *loopControl.program.root->children[0]->children[0];
    const auto& whileNode = *loopBlock.children[0];
    if (whileNode.children.size() != 2 ||
        whileNode.children[1]->children[0]->children[1]->children[0]->kind != AstKind::BreakStmt ||
        whileNode.children[1]->children[1]->kind != AstKind::ContinueStmt)
        return fail("loop-control statements have dedicated AST nodes");

    auto missingLoopControlTerminator = parse("@main { while true { break } return 0; }");
    if (missingLoopControlTerminator.valid() ||
        missingLoopControlTerminator.diagnostics.empty() ||
        missingLoopControlTerminator.diagnostics.front().code != "VPARSE001")
        return fail("loop-control statements require a semicolon");

    auto multipleLoopControlStatements = parse("@main { while true { continue; break; } return 0; }");
    if (!multipleLoopControlStatements.valid())
        return fail("multiple loop-control statements parse in one loop body");

    auto floatingLiteral = parse("@main { variable ratio: f64 = 1.25e2; return 0; }");
    if (!floatingLiteral.valid())
        return fail("decimal and exponent floating literals parse as one token");
    const auto& floatingBlock = *floatingLiteral.program.root->children[0]->children[0];
    const auto& floatingDeclaration = *floatingBlock.children[0];
    if (floatingDeclaration.children.size() != 2 ||
        floatingDeclaration.children[1]->kind != AstKind::LiteralExpr ||
        floatingDeclaration.children[1]->value != "1.25e2")
        return fail("floating literal spelling is preserved in the AST");

    std::cout << "Volt Basic parser tests: PASS\n";
    return 0;
}
