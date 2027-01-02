#include "cfg_lowering.hpp"
#include "../backend/rv64_cfg_codegen.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"
#include "../sema/basic_semantic.hpp"

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

volt::frontend::ParseResult parse(const std::string& source) {
    volt::frontend::Lexer lexer(source);
    volt::frontend::BasicParser parser(lexer.scan());
    return parser.parse();
}

void testI64FunctionLowersAndEmits() {
    auto parsed = parse(R"(function widen(value: i64) returns i64 {
        return value + 5000000000;
    }
    @main { return 0; })");
    require(parsed.valid(), "i64 function source must parse");
    const auto checked = [&] {
        volt::sema::BasicSemanticAnalyzer analyzer;
        return analyzer.analyze(parsed.program);
    }();
    require(checked.valid(), "i64 parameter, literal and result must pass semantic analysis");
    const auto functions = volt::ir::cfg::lowerAstModuleToCfg(parsed.program);
    require(functions.size() == 2, "i64 module must lower entry and function");
    require(volt::ir::cfg::verify(functions[1]).valid(), "i64 function CFG must verify");
    const auto emitted = volt::backend::rv64::emitModule(functions);
    require(emitted.valid(), "i64 Volt function must link into RV64 module code");
}

void testImportedFunctionLowersAndLinksIntoModule() {
    auto entry = parse(R"(module App.Main;
        import Math.Basic as Math;
        @main { return Math.add(20, 22); }
    )");
    auto imported = parse(R"(module Math.Basic;
        function add(left: i32, right: i32) returns i32 {
            return left + right;
        }
    )");
    require(entry.valid() && imported.valid(), "imported-call fixtures must parse");
    auto retained = std::make_shared<volt::frontend::AstProgram>(std::move(imported.program));
    volt::module::Resolution graph;
    graph.modules.push_back({"Math.Basic", "Math/Basic.xl", {},
        {{"add", {"i32", "i32"}, "i32"}}, retained});
    const auto functions =
        volt::ir::cfg::lowerAstModuleToCfg(entry.program, "main", &graph);
    require(functions.size() == 2,
        "entry point and imported module function must both lower into the CFG module");
    require(functions[1].name == "__volt_mod_Math_Basic__add",
        "imported function must receive a stable qualified linker symbol");
    for (const auto& function : functions)
        require(volt::ir::cfg::verify(function).valid(),
            "entry and imported function CFGs must verify");
    const auto emitted = volt::backend::rv64::emitModule(functions, "main");
    require(emitted.valid(),
        "RV64 module codegen must resolve imported calls against compiled module functions");
    require(emitted.callRelocations.empty(),
        "all imported function call relocations must be resolved inside the module");
}


void testImportedI64FunctionCallsUseTheRv64Abi() {
    auto entry = parse(R"(module App.Main;
        import Math.Basic as Math;
        @main {
            variable result: i64 = Math.add(4294967296, 8589934592);
            if result == 12884901888 { return 0; }
            return 1;
        }
    )");
    auto imported = parse(R"(module Math.Basic;
        function add(left: i64, right: i64) returns i64 {
            return left + right;
        }
    )");
    require(entry.valid() && imported.valid(), "imported i64 fixtures must parse");
    auto retained = std::make_shared<volt::frontend::AstProgram>(std::move(imported.program));
    volt::module::Resolution graph;
    graph.modules.push_back({"Math.Basic", "Math/Basic.xl", {},
        {{"add", {"i64", "i64"}, "i64"}}, retained});
    const auto functions = volt::ir::cfg::lowerAstModuleToCfg(entry.program, "main", &graph);
    require(functions.size() == 2, "imported i64 call must lower both entry and callee");
    bool sawI64Call = false;
    for (const auto& function : functions) {
        require(volt::ir::cfg::verify(function).valid(), "imported i64 CFGs must verify");
        for (const auto& block : function.blocks)
            for (const auto& instruction : block.instructions)
                if (instruction.op == volt::ir::cfg::Op::Call)
                    sawI64Call = instruction.type == volt::ir::Type::I64 &&
                        instruction.arguments.size() == 2;
    }
    require(sawI64Call, "imported i64 signature must reach CFG call lowering");
    const auto emitted = volt::backend::rv64::emitModule(functions, "main");
    require(emitted.valid() && emitted.callRelocations.empty(),
        "imported i64 call must link into the RV64 module");
}

void testImportedI64CallRejectsWrongArgumentType() {
    auto entry = parse(R"(module App.Main; import Math.Basic as Math;
        @main { return Math.add(true, false); }
    )");
    auto imported = parse(R"(module Math.Basic;
        function add(left: i64, right: i64) returns i64 { return left + right; }
    )");
    auto retained = std::make_shared<volt::frontend::AstProgram>(std::move(imported.program));
    volt::module::Resolution graph;
    graph.modules.push_back({"Math.Basic", "Math/Basic.xl", {},
        {{"add", {"i64", "i64"}, "i64"}}, retained});
    bool rejected = false;
    try { (void)volt::ir::cfg::lowerAstModuleToCfg(entry.program, "main", &graph); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA") != std::string::npos ||
            std::string(error.what()).find("VCFGLOW049") != std::string::npos;
    }
    require(entry.valid() && imported.valid(), "wrong imported i64 argument fixture must parse");
    require(rejected, "imported i64 call must reject mismatched i32 arguments");
}

void testImportedI64CallRejectsWrongArity() {
    auto entry = parse(R"(module App.Main; import Math.Basic as Math;
        @main { return Math.add(4294967296); }
    )");
    auto imported = parse(R"(module Math.Basic;
        function add(left: i64, right: i64) returns i64 { return left + right; }
    )");
    auto retained = std::make_shared<volt::frontend::AstProgram>(std::move(imported.program));
    volt::module::Resolution graph;
    graph.modules.push_back({"Math.Basic", "Math/Basic.xl", {},
        {{"add", {"i64", "i64"}, "i64"}}, retained});
    bool rejected = false;
    try { (void)volt::ir::cfg::lowerAstModuleToCfg(entry.program, "main", &graph); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA") != std::string::npos ||
            std::string(error.what()).find("VCFGLOW048") != std::string::npos;
    }
    require(entry.valid() && imported.valid(), "wrong imported i64 arity fixture must parse");
    require(rejected, "imported i64 call must reject an incorrect argument count");
}


void testImportedMixedWidthIntegerArgumentsUseTheRv64Abi() {
    auto entry = parse(R"(module App.Main;
        import Math.Basic as Math;
        @main {
            variable result: i64 = Math.select(4294967296, 42);
            if result == 4294967296 { return 0; }
            return 1;
        }
    )");
    auto imported = parse(R"(module Math.Basic;
        function select(wide: i64, narrow: i32) returns i64 {
            return wide;
        }
    )");
    require(entry.valid() && imported.valid(),
        "mixed i64/i32 imported-call fixtures must parse");
    volt::sema::BasicSemanticAnalyzer analyzer;
    require(analyzer.analyze(entry.program).valid(),
        "mixed-width imported call must pass semantic signature checking");
    auto retained = std::make_shared<volt::frontend::AstProgram>(std::move(imported.program));
    volt::module::Resolution graph;
    graph.modules.push_back({"Math.Basic", "Math/Basic.xl", {},
        {{"select", {"i64", "i32"}, "i64"}}, retained});
    const auto functions =
        volt::ir::cfg::lowerAstModuleToCfg(entry.program, "main", &graph);
    require(functions.size() == 2,
        "mixed-width imported call must lower entry and imported function");
    bool sawMixedCall = false;
    for (const auto& function : functions) {
        require(volt::ir::cfg::verify(function).valid(),
            "mixed-width imported CFG must verify");
        for (const auto& block : function.blocks) {
            for (const auto& instruction : block.instructions) {
                if (instruction.op != volt::ir::cfg::Op::Call) continue;
                sawMixedCall = instruction.type == volt::ir::Type::I64 &&
                    instruction.arguments.size() == 2 &&
                    volt::ir::cfg::verify(function).valid();
            }
        }
    }
    require(sawMixedCall,
        "mixed-width imported signature must preserve its i64 result and two arguments");
    const auto emitted = volt::backend::rv64::emitModule(functions, "main");
    require(emitted.valid() && emitted.callRelocations.empty(),
        "mixed-width imported call must emit and resolve RV64 code");
}

void testIfElsePhi() {
    auto parsed = parse(R"(@main {
        variable result: i32 = 0;
        if 1 < 2 {
            result = 10;
        } else {
            result = 20;
        }
        return result;
    })");
    require(parsed.valid(), "if/else sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "if/else CFG must verify");
    const auto text = volt::ir::cfg::format(function);
    require(text.find("cond_branch") != std::string::npos, "if/else must lower to a conditional branch");
    require(text.find("phi i32") != std::string::npos, "if/else assignments must merge through an SSA phi");
}

void testWhileBreakContinueAndLoopPhi() {
    auto parsed = parse(R"(@main {
        variable count: i32 = 0;
        while count < 5 {
            count = count + 1;
            if count == 3 {
                break;
            } else {
                continue;
            }
        }
        return count;
    })");
    require(parsed.valid(), "while/break/continue sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "while/break/continue CFG must verify");
    const auto text = volt::ir::cfg::format(function);
    require(text.find("phi i32") != std::string::npos, "loop-carried value must use an SSA phi");
    require(text.find("cond_branch") != std::string::npos, "while condition must use a conditional branch");
    require(text.find("branch bb") != std::string::npos, "break/continue must use explicit CFG branches");
}

void testNestedLoopTargets() {
    auto parsed = parse(R"(@main {
        variable outer: i32 = 0;
        while outer < 2 {
            variable inner: i32 = 0;
            while inner < 2 {
                inner = inner + 1;
                if inner == 1 { continue; }
                break;
            }
            outer = outer + 1;
        }
        return outer;
    })");
    require(parsed.valid(), "nested-loop sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "nested-loop CFG must verify");
}

void testAllScalarComparisons() {
    auto parsed = parse(R"(@main {
        variable value: i32 = 2;
        if value != 0 { value = value + 1; }
        if value <= 3 { value = value + 1; }
        if value >= 3 { value = value + 1; }
        if value < 9 { value = value + 1; }
        if value > 0 { value = value + 1; }
        value = value % 5;
        return value;
    })");
    require(parsed.valid(), "scalar comparison sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "all scalar comparisons must verify");
    const auto text = volt::ir::cfg::format(function);
    require(text.find("icmp.ne") != std::string::npos, "not-equal must lower to CFG");
    require(text.find("icmp.le") != std::string::npos, "less-equal must lower to CFG");
    require(text.find("icmp.lt") != std::string::npos, "strict less-than must lower to CFG");
    require(text.find("rem i32") != std::string::npos, "remainder must lower to CFG");
}

void testBooleanLiteralComparisons() {
    auto parsed = parse("@main { if true == false { return 1; } if true != false { return 2; } return 0; }");
    require(parsed.valid(), "boolean comparison sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "boolean comparisons must verify");
    const auto text = volt::ir::cfg::format(function);
    require(text.find("icmp.eq") != std::string::npos, "boolean equality must lower to CFG");
    require(text.find("icmp.ne") != std::string::npos, "boolean inequality must lower to CFG");
}

void testBooleanLocalsAndBranchConditions() {
    auto parsed = parse(R"(@main {
        variable ready: bool = false;
        if not ready {
            ready = true;
        }
        while ready {
            ready = false;
        }
        if not ready {
            return 1;
        } else {
            return 0;
        }
    })");
    require(parsed.valid(), "bool local sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "bool local CFG must verify");
    bool hasBoolPhi = false;
    for (const auto& block : function.blocks)
        for (const auto& instruction : block.instructions)
            if (instruction.op == volt::ir::cfg::Op::Phi &&
                instruction.type == volt::ir::Type::I1)
                hasBoolPhi = true;
    require(hasBoolPhi, "bool assignment across branches must merge through an i1 phi");
    const auto emitted = volt::backend::rv64::emitCfg(function);
    require(emitted.valid(), "RV64 backend must emit bool locals and conditions");
}

void testMinimumSignedI32Literal() {
    auto parsed = parse("@main { variable minimum: i32 = -2147483648; return minimum; }");
    require(parsed.valid(), "minimum signed i32 source must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "minimum signed i32 CFG must verify");
    require(volt::ir::cfg::format(function).find("-2147483648") != std::string::npos,
            "minimum signed i32 must remain an exact constant");
}

void testShortCircuitBooleanConditions() {
    auto parsed = parse(R"(@main {
        variable value: i32 = 0;
        if true or value < 2 {
            value = value + 1;
        }
        if not (value == 0) and value <= 3 {
            value = value + 1;
        }
        while value < 5 and value != 4 {
            value = value + 1;
        }
        return value;
    })");
    require(parsed.valid(), "short-circuit sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "short-circuit CFG must verify");
    const auto text = volt::ir::cfg::format(function);
    std::size_t branches = 0;
    for (std::size_t pos = 0; (pos = text.find("cond_branch", pos)) != std::string::npos; pos += 11)
        ++branches;
    require(branches >= 6, "and/or/not must lower into short-circuit conditional branches");
}

void testBoolValuedLogicalExpressions() {
    auto parsed = parse(R"(@main {
        variable first: bool = true;
        variable second: bool = false;
        variable combined: bool = first and not second;
        combined = combined or (first and second);
        if combined { return 1; }
        return 0;
    })");
    require(parsed.valid(), "bool-valued logical expression sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "bool-valued logical expression CFG must verify");
    std::size_t boolPhis = 0;
    for (const auto& block : function.blocks)
        for (const auto& instruction : block.instructions)
            if (instruction.op == volt::ir::cfg::Op::Phi &&
                instruction.type == volt::ir::Type::I1) ++boolPhis;
    require(boolPhis >= 2, "and/or expressions must materialize bool SSA phi values");
}

void testLogicalExpressionRejectsNonBooleanOperands() {
    auto parsed = parse(R"(@main {
        variable invalid: bool = 1 and 2;
        if invalid { return 1; }
        return 0;
    })");
    require(parsed.valid(), "non-bool logical operands must parse structurally");
    bool rejected = false;
    try { (void)volt::ir::cfg::lowerAstToCfg(parsed.program); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA125") != std::string::npos;
    }
    require(rejected, "semantic analysis must reject non-bool logical operands");
}

void testLexicalShadowingAndScopeExit() {
    auto parsed = parse(R"(@main {
        variable result: i32 = 1;
        {
            variable result: i32 = 99;
            result = 7;
        }
        {
            variable temporary: i32 = 12;
            result = result + 3;
        }
        return result;
    })");
    require(parsed.valid(), "lexical shadowing sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "lexical shadowing CFG must verify");
    const auto& instructions = function.blocks.front().instructions;
    require(instructions.size() == 6, "nested declarations must not leak into the outer scope");
    require(instructions.front().op == volt::ir::cfg::Op::Constant &&
            instructions.front().immediate == 1, "outer declaration must remain the first binding");
    require(instructions.back().op == volt::ir::cfg::Op::Add &&
            instructions.back().lhs == instructions.front().result,
            "assignment after scope exit must read the outer binding, not the shadow");
    require(function.blocks.front().terminator.return_value == instructions.back().result,
            "return must use the updated outer binding");
}

void testShadowingInsideConditionalBranches() {
    auto parsed = parse(R"(@main {
        variable result: i32 = 1;
        if true {
            variable result: i32 = 20;
            result = result + 1;
        } else {
            result = 5;
        }
        return result;
    })");
    require(parsed.valid(), "conditional shadowing sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "conditional shadowing CFG must verify");
    bool hasMerge = false;
    for (const auto& block : function.blocks)
        for (const auto& instruction : block.instructions)
            if (instruction.op == volt::ir::cfg::Op::Phi) hasMerge = true;
    require(hasMerge, "outer variable assignments must merge after conditional scope exit");
}

void testShadowedBindingOnLoopExit() {
    auto parsed = parse(R"(@main {
        variable result: i32 = 1;
        while true {
            {
                variable result: i32 = 99;
                break;
            }
        }
        return result;
    })");
    require(parsed.valid(), "shadowed loop-exit sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "shadowed loop-exit CFG must verify");
    bool returnsOuter = false;
    volt::ir::cfg::ValueId returned = 0;
    for (const auto& block : function.blocks)
        if (block.terminator.kind == volt::ir::cfg::TerminatorKind::Return)
            returned = block.terminator.return_value;
    for (const auto& definitionBlock : function.blocks) {
        for (const auto& instruction : definitionBlock.instructions) {
            if (instruction.op != volt::ir::cfg::Op::Phi || instruction.result != returned)
                continue;
            for (const auto& incoming : instruction.incoming) {
                for (const auto& sourceBlock : function.blocks)
                    for (const auto& value : sourceBlock.instructions)
                        if (value.result == incoming.value &&
                            value.op == volt::ir::cfg::Op::Constant && value.immediate == 1)
                            returnsOuter = true;
            }
        }
    }
    require(returnsOuter, "break edge must restore the outer binding rather than the shadow");
}

void testDuplicateDeclarationInSameScopeRejected() {
    auto parsed = parse(R"(@main {
        variable value: i32 = 1;
        variable value: i32 = 2;
        return value;
    })");
    require(parsed.valid(), "duplicate declaration is syntactically valid");
    bool rejected = false;
    try { (void)volt::ir::cfg::lowerAstToCfg(parsed.program); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA") != std::string::npos;
    }
    require(rejected, "semantic analysis must reject duplicate declarations in one scope");
}

void testImmutableConstantLocalLowering() {
    auto parsed = parse(R"(@main {
        constant base: i32 = 40;
        variable result: i32 = base + 2;
        return result;
    })");
    require(parsed.valid(), "constant local sample must parse");
    const auto function = volt::ir::cfg::lowerAstToCfg(parsed.program);
    require(volt::ir::cfg::verify(function).valid(), "constant local CFG must verify");
    bool hasConstantForty = false;
    for (const auto& block : function.blocks)
        for (const auto& instruction : block.instructions)
            hasConstantForty |= instruction.op == volt::ir::cfg::Op::Constant &&
                                instruction.type == volt::ir::Type::I32 && instruction.immediate == 40;
    require(hasConstantForty, "immutable local initializer must lower into an SSA constant");
}

void testImmutableConstantAssignmentRejected() {
    auto parsed = parse(R"(@main {
        constant limit: i32 = 10;
        limit = 11;
        return limit;
    })");
    require(parsed.valid(), "constant assignment sample must parse structurally");
    bool rejected = false;
    try { (void)volt::ir::cfg::lowerAstToCfg(parsed.program); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA") != std::string::npos;
    }
    require(rejected, "semantic analysis must reject mutation of immutable constants");
}


void testRuntimeValueDependentFunctionCallAbi() {
    auto parsed = parse(R"(function increment(value: i32) returns i32 {
        return value + 1;
    }
    function twice(value: i32) returns i32 {
        return increment(increment(value));
    }
    @main {
        variable input: i32 = 40;
        return twice(input);
    })");
    require(parsed.valid(), "function-call sample must parse");
    const auto module = volt::ir::cfg::lowerAstModuleToCfg(parsed.program);
    require(module.size() == 3, "module must lower @main and both function definitions");
    std::size_t calls = 0;
    std::size_t parameters = 0;
    for (const auto& function : module) {
        require(volt::ir::cfg::verify(function).valid(), "each function CFG must verify");
        for (const auto& block : function.blocks)
            for (const auto& instruction : block.instructions) {
                if (instruction.op == volt::ir::cfg::Op::Call) ++calls;
                if (instruction.op == volt::ir::cfg::Op::Parameter) ++parameters;
            }
    }
    require(calls == 3, "nested functions must remain real call instructions in CFG");
    require(parameters == 2, "both function parameters must map to ABI argument registers");
    const auto emitted = volt::backend::rv64::emitModule(module);
    require(emitted.valid(), "RV64 module linker must resolve direct function-call relocations");
    std::size_t jalCalls = 0;
    std::size_t jalrReturns = 0;
    for (std::uint32_t word : emitted.instructions) {
        if ((word & 0x7FU) == 0x6FU && ((word >> 7U) & 0x1FU) == 1U) ++jalCalls;
        if ((word & 0x7FU) == 0x67U && ((word >> 7U) & 0x1FU) == 0U) ++jalrReturns;
    }
    require(jalCalls == 3, "linked RV64 code must contain all direct JAL calls");
    require(jalrReturns == 2, "non-entry functions must return through JALR");
}

void testStackPassedFunctionArgumentsUseTheRv64Abi() {
    auto parsed = parse(R"(function tenth(a0: i32, a1: i32, a2: i32, a3: i32, a4: i32,
        a5: i32, a6: i32, a7: i32, a8: i32, a9: i32) returns i32 {
        return a0 + a9;
    }
    @main {
        return tenth(1, 2, 3, 4, 5, 6, 7, 8, 9, 10);
    })");
    require(parsed.valid(), "ten-argument function sample must parse");
    const auto module = volt::ir::cfg::lowerAstModuleToCfg(parsed.program);
    require(module.size() == 2, "ten-argument module must contain entry and callee CFGs");
    std::size_t parameters = 0;
    std::size_t calls = 0;
    for (const auto& function : module) {
        require(volt::ir::cfg::verify(function).valid(), "stack-argument CFGs must verify");
        for (const auto& block : function.blocks)
            for (const auto& instruction : block.instructions) {
                if (instruction.op == volt::ir::cfg::Op::Parameter) ++parameters;
                if (instruction.op == volt::ir::cfg::Op::Call) ++calls;
            }
    }
    require(parameters == 10, "all ten function parameters must be represented in CFG");
    require(calls == 1, "entry must contain one ten-argument call");
    const auto emitted = volt::backend::rv64::emitModule(module);
    require(emitted.valid(), "RV64 linker must emit stack-passed arguments beyond a0-a7");
    bool hasOutgoingStackStore = false;
    bool hasIncomingStackLoad = false;
    for (std::uint32_t word : emitted.instructions) {
        const std::uint32_t opcode = word & 0x7FU;
        const std::uint32_t funct3 = (word >> 12U) & 0x7U;
        const std::uint32_t rs1 = (word >> 15U) & 0x1FU;
        const std::uint32_t immediateS =
            ((word >> 25U) << 5U) | ((word >> 7U) & 0x1FU);
        const std::uint32_t immediateI = (word >> 20U) & 0xFFFU;
        if (opcode == 0x23U && funct3 == 3U && rs1 == 2U && immediateS == 0U)
            hasOutgoingStackStore = true;
        if (opcode == 0x03U && funct3 == 3U && rs1 == 2U && immediateI >= 16U)
            hasIncomingStackLoad = true;
    }
    require(hasOutgoingStackStore, "caller must write the ninth and tenth arguments to its outgoing stack area");
    require(hasIncomingStackLoad, "callee must read stack-passed arguments after its prologue");
}

void testRecursiveFunctionCallsUseTheAbi() {
    auto parsed = parse(R"(function recurse(value: i32) returns i32 {
        if value == 0 { return 0; }
        return recurse(value - 1);
    }
    @main { return recurse(3); })");
    require(parsed.valid(), "recursive function sample must parse");
    const auto module = volt::ir::cfg::lowerAstModuleToCfg(parsed.program);
    require(module.size() == 2, "recursive module must include entry and recursive function");
    const auto emitted = volt::backend::rv64::emitModule(module);
    require(emitted.valid(), "recursive direct calls must link through the RV64 ABI");
}
void testI64FunctionCallsUseTheRv64Abi() {
    auto parsed = parse(R"(function add64(left: i64, right: i64) returns i64 {
        return left + right;
    }
    @main {
        variable answer: i64 = add64(9223372034707280000, 2147483648);
        if answer == 9223372036854763648 { return 0; }
        return 1;
    })");
    require(parsed.valid(), "i64 function-call sample must parse");
    const auto module = volt::ir::cfg::lowerAstModuleToCfg(parsed.program);
    require(module.size() == 2, "i64 call module must contain entry and callee CFGs");
    bool sawI64Call = false;
    for (const auto& function : module) {
        require(volt::ir::cfg::verify(function).valid(), "i64 call CFGs must verify");
        for (const auto& block : function.blocks)
            for (const auto& instruction : block.instructions)
                if (instruction.op == volt::ir::cfg::Op::Call) {
                    sawI64Call = instruction.type == volt::ir::Type::I64 &&
                        instruction.arguments.size() == 2;
                }
    }
    require(sawI64Call, "call result and arguments must preserve i64 types");
    const auto emitted = volt::backend::rv64::emitModule(module);
    require(emitted.valid(), "RV64 backend must emit full-width i64 calls and returns");
    require(volt::ir::cfg::format(module.front()).find("call i64 @add64") != std::string::npos,
        "CFG formatter must display the call's actual i64 result type");
}

void testI64StackPassedArgumentsUseTheRv64Abi() {
    auto parsed = parse(R"(function tenth(a0: i64, a1: i64, a2: i64, a3: i64, a4: i64,
        a5: i64, a6: i64, a7: i64, a8: i64, a9: i64) returns i64 {
        return a0 + a9;
    }
    @main {
        variable result: i64 = tenth(4294967296, 8589934592, 12884901888, 17179869184,
            21474836480, 25769803776, 30064771072, 34359738368,
            38654705664, 42949672960);
        if result == 47244640256 { return 0; }
        return 1;
    })");
    require(parsed.valid(), "ten-i64-argument function sample must parse");
    const auto module = volt::ir::cfg::lowerAstModuleToCfg(parsed.program);
    require(module.size() == 2, "ten-i64-argument module must contain entry and callee CFGs");
    const auto emitted = volt::backend::rv64::emitModule(module);
    require(emitted.valid(), "RV64 backend must emit stack-passed i64 arguments");
    bool hasOutgoingI64Store = false;
    bool hasIncomingI64Load = false;
    for (std::uint32_t word : emitted.instructions) {
        const std::uint32_t opcode = word & 0x7FU;
        const std::uint32_t funct3 = (word >> 12U) & 0x7U;
        const std::uint32_t rs1 = (word >> 15U) & 0x1FU;
        const std::uint32_t immediateS =
            ((word >> 25U) << 5U) | ((word >> 7U) & 0x1FU);
        const std::uint32_t immediateI = (word >> 20U) & 0xFFFU;
        if (opcode == 0x23U && funct3 == 3U && rs1 == 2U && immediateS == 0U)
            hasOutgoingI64Store = true;
        if (opcode == 0x03U && funct3 == 3U && rs1 == 2U && immediateI >= 16U)
            hasIncomingI64Load = true;
    }
    require(hasOutgoingI64Store, "caller must store stack-passed i64 values with SD");
    require(hasIncomingI64Load, "callee must load stack-passed i64 values with LD");
}

void testSemanticGateRejectsBreakOutsideLoop() {
    auto parsed = parse("@main { break; return 0; }");
    require(parsed.valid(), "out-of-loop break sample must parse structurally");
    bool rejected = false;
    try { (void)volt::ir::cfg::lowerAstToCfg(parsed.program); }
    catch (const std::exception& error) {
        rejected = std::string(error.what()).find("VSEMA138") != std::string::npos;
    }
    require(rejected, "semantic validation must reject break outside a loop before lowering");
}
} // namespace

int main() {
    try {
        testI64FunctionLowersAndEmits();
        testImportedFunctionLowersAndLinksIntoModule();
        testImportedI64FunctionCallsUseTheRv64Abi();
        testImportedMixedWidthIntegerArgumentsUseTheRv64Abi();
        testImportedI64CallRejectsWrongArgumentType();
        testImportedI64CallRejectsWrongArity();
        testIfElsePhi();
        testWhileBreakContinueAndLoopPhi();
        testNestedLoopTargets();
        testAllScalarComparisons();
        testBooleanLocalsAndBranchConditions();
        testShortCircuitBooleanConditions();
        testBoolValuedLogicalExpressions();
        testLogicalExpressionRejectsNonBooleanOperands();
        testMinimumSignedI32Literal();
        testBooleanLiteralComparisons();
        testLexicalShadowingAndScopeExit();
        testShadowingInsideConditionalBranches();
        testShadowedBindingOnLoopExit();
        testDuplicateDeclarationInSameScopeRejected();
        testImmutableConstantLocalLowering();
        testImmutableConstantAssignmentRejected();
        testRuntimeValueDependentFunctionCallAbi();
        testStackPassedFunctionArgumentsUseTheRv64Abi();
        testRecursiveFunctionCallsUseTheAbi();
        testI64FunctionCallsUseTheRv64Abi();
        testI64StackPassedArgumentsUseTheRv64Abi();
        testSemanticGateRejectsBreakOutsideLoop();
    } catch (const std::exception& error) {
        std::cerr << "Volt AST-to-CFG lowering tests failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt AST-to-CFG lowering tests: PASS\n";
    return 0;
}