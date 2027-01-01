#include "lowering.hpp"
#include "format.hpp"
#include "optimizer.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

using volt::frontend::AstKind;
using volt::frontend::AstNode;
using volt::frontend::AstProgram;

AstProgram makeProgram(std::unique_ptr<AstNode> expression) {
    AstProgram program;
    auto& root = program.createRoot();
    auto main = std::make_unique<AstNode>(AstKind::MainDecl);
    auto block = std::make_unique<AstNode>(AstKind::BlockStmt);
    auto ret = std::make_unique<AstNode>(AstKind::ReturnStmt);
    if (expression) ret->append(std::move(expression));
    block->append(std::move(ret));
    main->append(std::move(block));
    root.append(std::move(main));
    return program;
}

std::unique_ptr<AstNode> literal(const char* value) {
    return std::make_unique<AstNode>(AstKind::LiteralExpr, volt::frontend::SourceSpan{}, value);
}

std::unique_ptr<AstNode> binary(const char* op, std::unique_ptr<AstNode> lhs,
                                std::unique_ptr<AstNode> rhs) {
    auto node = std::make_unique<AstNode>(AstKind::BinaryExpr, volt::frontend::SourceSpan{}, op);
    node->append(std::move(lhs));
    node->append(std::move(rhs));
    return node;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void testArithmeticLowering() {
    auto program = makeProgram(binary("+", literal("7"),
        binary("*", literal("3"), literal("4"))));
    const auto function = volt::ir::lowerAst(program);
    require(volt::ir::verify(function).valid(), "lowered arithmetic IR must verify");
    const std::string text = volt::ir::format(function);
    require(text.find("mul i32") != std::string::npos, "multiplication must remain an IR operation");
    require(text.find("add i32") != std::string::npos, "addition must remain an IR operation");
    const auto optimized = volt::ir::optimize(function);
    require(volt::ir::verify(optimized.function).valid(), "optimized lowered IR must verify");
    require(optimized.stats.constantsFolded == 2, "optimizer must fold both arithmetic operations");
}

void testUnaryLowering() {
    auto unary = std::make_unique<AstNode>(AstKind::UnaryExpr, volt::frontend::SourceSpan{}, "-");
    unary->append(literal("9"));
    auto program = makeProgram(std::move(unary));
    const auto function = volt::ir::lowerAst(program);
    require(volt::ir::format(function).find("neg i32") != std::string::npos,
            "unary minus must lower to negate");
}

void testSemanticGateRejectsVoidEntryReturn() {
    auto program = makeProgram(nullptr);
    bool rejected = false;
    try { (void)volt::ir::lowerAst(program); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA107") != std::string::npos;
    }
    require(rejected, "@main must return a value under the Volt executable entry contract");
}


void testLocalVariableAndAssignmentLowering() {
    const std::string source = R"(@main {
        variable count: i32 = 4;
        count = count * 3;
        count = count + 2;
        return count;
    })";
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    auto parsed = parser.parse();
    require(parsed.valid(), "local-variable source must parse");
    const auto function = volt::ir::lowerAst(parsed.program);
    require(volt::ir::verify(function).valid(), "local-variable IR must verify");
    const std::string text = volt::ir::format(function);
    require(text.find("mul i32") != std::string::npos, "local reassignment must lower multiplication");
    require(text.find("add i32") != std::string::npos, "local reassignment must lower addition");
    require(text.find("ret i32") != std::string::npos, "local variable value must be returned");
}


void testNestedBlockScopeLowering() {
    const std::string source = R"(@main {
        variable total: i32 = 1;
        {
            variable increment: i32 = 4;
            total = total + increment;
        }
        return total;
    })";
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    auto parsed = parser.parse();
    require(parsed.valid(), "nested-block source must parse");
    const auto function = volt::ir::lowerAst(parsed.program);
    require(volt::ir::verify(function).valid(), "nested-block IR must verify");
    const std::string text = volt::ir::format(function);
    require(text.find("add i32") != std::string::npos,
            "nested block must resolve local values and update an outer SSA value");
}

void testSemanticGateRejectsInvalidAssignmentBeforeLowering() {
    const std::string source = R"(@main {
        constant score: i32 = 1;
        score = 2;
        return score;
    })";
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    auto parsed = parser.parse();
    require(parsed.valid(), "invalid-assignment source must parse before semantic analysis");
    bool rejected = false;
    try { (void)volt::ir::lowerAst(parsed.program); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA004") != std::string::npos;
    }
    require(rejected, "semantic gate must reject assignment to immutable constant before IR lowering");
}

void testRejectsMalformedAst() {
    auto malformed = std::make_unique<AstNode>(AstKind::BinaryExpr, volt::frontend::SourceSpan{}, "+");
    malformed->append(literal("1"));
    auto program = makeProgram(std::move(malformed));
    bool rejected = false;
    try { (void)volt::ir::lowerAst(program); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "malformed binary AST must be rejected");
}

void testRejectsOutOfRangeLiteral() {
    auto program = makeProgram(literal("2147483648"));
    bool rejected = false;
    try { (void)volt::ir::lowerAst(program); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "out-of-range i32 literal must be rejected");
}

void testRejectsUnsupportedExpression() {
    auto identifier = std::make_unique<AstNode>(AstKind::IdentifierExpr,
                                                 volt::frontend::SourceSpan{}, "value");
    auto program = makeProgram(std::move(identifier));
    bool rejected = false;
    try { (void)volt::ir::lowerAst(program); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "identifier expression must be rejected until variable lowering exists");
}

} // namespace

int main() {
    try {
        testArithmeticLowering();
        testUnaryLowering();
        testSemanticGateRejectsVoidEntryReturn();
        testLocalVariableAndAssignmentLowering();
        testNestedBlockScopeLowering();
        testSemanticGateRejectsInvalidAssignmentBeforeLowering();
        testRejectsMalformedAst();
        testRejectsOutOfRangeLiteral();
        testRejectsUnsupportedExpression();
    } catch (const std::exception& error) {
        std::cerr << "Volt IR AST lowering test failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt IR AST lowering tests passed\n";
    return 0;
}
