#include "basic_semantic.hpp"
#include "../module/module_resolver.hpp"
#include "../frontend/lexer.hpp"
#include "../frontend/parser.hpp"

#include <iostream>
#include <string>
#include <utility>

namespace {
volt::sema::BasicSemanticResult analyze(std::string source) {
    volt::frontend::Lexer lexer(std::move(source));
    volt::frontend::BasicParser parser(lexer.scan());
    auto parsed = parser.parse();
    if (!parsed.valid()) {
        volt::sema::BasicSemanticResult result;
        result.diagnostics.push_back({volt::sema::Diagnostic::Severity::Error,
            "TESTPARSE", "test source failed to parse", {}});
        return result;
    }
    volt::sema::BasicSemanticAnalyzer analyzer;
    return analyzer.analyze(parsed.program);
}
int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}
bool hasCode(const volt::sema::BasicSemanticResult& result, const std::string& code) {
    for (const auto& diagnostic : result.diagnostics)
        if (diagnostic.code == code) return true;
    return false;
}
}
int main() {
    const auto valid = analyze(R"(module Demo;
import System.Console;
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
    if (!valid.valid() || !hasCode(valid, "VSEMA201"))
        return fail("valid local declarations, function calls and control flow are accepted with external API warning");

    const auto immutable = analyze(R"(@main {
    constant score: i32 = 1;
    score = 2;
    return score;
})");
    if (immutable.valid() || !hasCode(immutable, "VSEMA004"))
        return fail("constant assignment is rejected");

    const auto unknown = analyze(R"(@main {
    return missingValue;
})");
    if (unknown.valid() || !hasCode(unknown, "VSEMA120"))
        return fail("unknown identifiers are rejected");

    const auto badCondition = analyze(R"(@main {
    if 42 {
        return 1;
    }
    return 0;
})");
    if (badCondition.valid() || !hasCode(badCondition, "VSEMA113"))
        return fail("non-bool conditions are rejected");

    const auto badCall = analyze(R"(function add(left: i32, right: i32) returns i32 {
    return left + right;
}
@main {
    return add(1);
})");
    if (badCall.valid() || !hasCode(badCall, "VSEMA131"))
        return fail("wrong function argument count is rejected");

    const auto badReturn = analyze(R"(function makeFlag() returns bool {
    return 1;
}
@main { return 0; })");
    if (badReturn.valid() || !hasCode(badReturn, "VSEMA108"))
        return fail("return type mismatch is rejected");

    const auto noMain = analyze("constant limit: i32 = 5;");
    if (noMain.valid() || !hasCode(noMain, "VSEMA103"))
        return fail("executable module requires exactly one @main");

    const auto validLoopControl = analyze(R"(@main {
    variable index: i32 = 0;
    while index < 10 {
        if index == 5 { break; }
        if index == 2 {
            index = index + 1;
            continue;
        }
        index = index + 1;
    }
    return index;
})");
    if (!validLoopControl.valid())
        return fail("break and continue are accepted inside nested while/if blocks");

    const auto invalidBreak = analyze("@main { break; return 0; }");
    if (invalidBreak.valid() || !hasCode(invalidBreak, "VSEMA138"))
        return fail("break outside a loop is rejected");

    const auto invalidContinue = analyze("@main { continue; return 0; }");
    if (invalidContinue.valid() || !hasCode(invalidContinue, "VSEMA139"))
        return fail("continue outside a loop is rejected");

    const auto nestedLoops = analyze(R"(@main {
    variable outer: i32 = 0;
    while outer < 3 {
        variable inner: i32 = 0;
        while inner < 3 {
            if inner == 1 { continue; }
            if outer == 2 { break; }
            inner = inner + 1;
        }
        outer = outer + 1;
    }
    return outer;
})");
    if (!nestedLoops.valid())
        return fail("nested loops preserve loop-control validity across nested if blocks");

    const auto loopDoesNotLeak = analyze(R"(@main {
    while true { return 0; }
    break;
    return 1;
})");
    if (loopDoesNotLeak.valid() || !hasCode(loopDoesNotLeak, "VSEMA138"))
        return fail("loop depth must not leak after a while body");

    const auto minimumI32 = analyze("@main { return -2147483648; }");
    if (!minimumI32.valid())
        return fail("minimum signed i32 is accepted only as unary-minus literal");

    const auto positiveOverflow = analyze("@main { return 2147483648; }");
    if (positiveOverflow.valid() || !hasCode(positiveOverflow, "VSEMA108"))
        return fail("i64 literal cannot silently narrow into the i32 @main result");


    const auto forwardCall = analyze(R"(function first(value: i32) returns i32 {
    return second(value);
}
function second(value: i32) returns i32 {
    return value + 1;
}
@main { return first(41); })");
    if (!forwardCall.valid())
        return fail("forward function references resolve after collecting module signatures");

    const auto recursiveCall = analyze(R"(function countdown(value: i32) returns i32 {
    if value == 0 { return 0; }
    return countdown(value - 1);
}
@main { return countdown(3); })");
    if (!recursiveCall.valid())
        return fail("recursive function calls resolve against the collected signature");

    const auto wrongArgumentType = analyze(R"(function identity(value: i32) returns i32 {
    return value;
}
@main { return identity(true); })");
    if (wrongArgumentType.valid() || !hasCode(wrongArgumentType, "VSEMA132"))
        return fail("function argument type mismatch is rejected");

    const auto tooManyArguments = analyze(R"(function identity(value: i32) returns i32 {
    return value;
}
@main { return identity(1, 2); })");
    if (tooManyArguments.valid() || !hasCode(tooManyArguments, "VSEMA131"))
        return fail("too many function arguments are rejected");

    const auto duplicateFunction = analyze(R"(function same(value: i32) returns i32 { return value; }
function same(value: i32) returns i32 { return value + 1; }
@main { return same(1); })");
    if (duplicateFunction.valid() || !hasCode(duplicateFunction, "VSEMA106"))
        return fail("duplicate function declarations are rejected");

    const auto duplicateParameter = analyze(R"(function invalid(value: i32, value: i32) returns i32 {
    return value;
}
@main { return 0; })");
    if (duplicateParameter.valid() || !hasCode(duplicateParameter, "VSEMA002"))
        return fail("duplicate function parameter names are rejected");

    const auto voidFunctionUsedAsValue = analyze(R"(function notify() returns void {
    return;
}
@main { variable result: i32 = notify(); return result; })");
    if (voidFunctionUsedAsValue.valid() || !hasCode(voidFunctionUsedAsValue, "VSEMA115"))
        return fail("void function result cannot initialize a value local");

    const auto missingReturn = analyze(R"(function maybe(flag: bool) returns i32 {
    if flag { return 1; }
}
@main { return 0; })");
    if (missingReturn.valid() || !hasCode(missingReturn, "VSEMA140"))
        return fail("non-void function must return on every reachable path");

    const auto completeBranchReturn = analyze(R"(function choose(flag: bool) returns i32 {
    if flag { return 1; } else { return 2; }
}
@main { return choose(true); })");
    if (!completeBranchReturn.valid())
        return fail("if/else with returns on both branches satisfies return completeness");

    const auto loopOnlyReturn = analyze(R"(function maybe(flag: bool) returns i32 {
    while flag { return 1; }
}
@main { return 0; })");
    if (loopOnlyReturn.valid() || !hasCode(loopOnlyReturn, "VSEMA140"))
        return fail("a loop that may execute zero times does not guarantee a return");

    const auto voidFallthrough = analyze(R"(function notify() returns void {
    if true { return; }
}
@main { return 0; })");
    if (!voidFallthrough.valid())
        return fail("void functions may fall through without an explicit return");

    volt::frontend::Lexer importedLexer(R"(import Math.Basic as Math;
@main { return Math.add(20, 22); })");
    volt::frontend::BasicParser importedParser(importedLexer.scan());
    auto importedProgram = importedParser.parse();
    if (!importedProgram.valid()) return fail("imported function fixture parses");
    volt::sema::BasicSemanticAnalyzer importedAnalyzer;
    volt::sema::BasicSemanticOptions importedOptions;
    importedOptions.importedFunctions.push_back({
        "Math", "add", {{volt::sema::TypeKind::I32}, {volt::sema::TypeKind::I32}},
        {volt::sema::TypeKind::I32}, {"Math.Basic", 1, 1}});
    const auto checkedImport = importedAnalyzer.analyze(importedProgram.program, importedOptions);
    if (!checkedImport.valid())
        return fail("loaded imported function interface checks argument and result types");

    volt::frontend::Lexer badImportedLexer(R"(import Math.Basic as Math;
@main { return Math.add(true, 22); })");
    volt::frontend::BasicParser badImportedParser(badImportedLexer.scan());
    auto badImportedProgram = badImportedParser.parse();
    volt::sema::BasicSemanticAnalyzer badImportedAnalyzer;
    const auto badImported = badImportedAnalyzer.analyze(badImportedProgram.program, importedOptions);
    if (badImported.valid() || !hasCode(badImported, "VSEMA132"))
        return fail("imported function argument type mismatch is rejected");

    volt::frontend::Lexer wrongImportedArityLexer(R"(import Math.Basic as Math;
@main { return Math.add(22); })");
    volt::frontend::BasicParser wrongImportedArityParser(wrongImportedArityLexer.scan());
    auto wrongImportedArityProgram = wrongImportedArityParser.parse();
    volt::sema::BasicSemanticAnalyzer wrongImportedArityAnalyzer;
    const auto wrongImportedArity = wrongImportedArityAnalyzer.analyze(wrongImportedArityProgram.program, importedOptions);
    if (wrongImportedArity.valid() || !hasCode(wrongImportedArity, "VSEMA131"))
        return fail("imported function argument count mismatch is rejected");

    volt::module::Resolution resolvedModules;
    resolvedModules.modules.push_back({"Math.Basic", "Math/Basic.xl", {},
        {{"add", {"i32", "i32"}, "i32"}}, {}});
    const auto collectedInterfaces =
        volt::sema::collectImportedFunctionInterfaces(importedProgram.program, resolvedModules);
    if (collectedInterfaces.size() != 1 ||
        collectedInterfaces.front().qualifier != "Math" ||
        collectedInterfaces.front().name != "add")
        return fail("resolved module graph exports are converted into imported semantic interfaces");
    volt::sema::BasicSemanticAnalyzer resolvedImportAnalyzer;
    volt::sema::BasicSemanticOptions resolvedImportOptions;
    resolvedImportOptions.importedFunctions = collectedInterfaces;
    const auto resolvedImport = resolvedImportAnalyzer.analyze(importedProgram.program, resolvedImportOptions);
    if (!resolvedImport.valid())
        return fail("module resolver exports feed imported function type checking");

    const auto i64Function = analyze(R"(function widen(value: i64) returns i64 {
        return value + 5000000000;
    }
    @main { return 0; })");
    if (!i64Function.valid())
        return fail("i64 function parameters, literals and return types are semantically valid");

    const auto i64Minimum = analyze(R"(function minimum() returns i64 {
        return -9223372036854775808;
    }
    @main { return 0; })");
    if (!i64Minimum.valid())
        return fail("minimum signed i64 literal is valid only under unary negation");

    const auto floatingBasic = analyze(R"(@main {
        variable ratio: f64 = 1.25;
        ratio = ratio * 2.0;
        if ratio >= 2.5 { return 0; }
        return 1;
    })");
    if (!floatingBasic.valid())
        return fail("finite decimal literals infer f64 and type-check in declarations, arithmetic and comparisons");

    const auto malformedFloat = analyze("@main { variable ratio: f64 = 1.2.3; return 0; }");
    if (malformedFloat.valid() || !hasCode(malformedFloat, "VSEMA141"))
        return fail("malformed decimal literal is rejected with a stable diagnostic");

    const auto overflowingFloat = analyze("@main { variable ratio: f64 = 1e9999; return 0; }");
    if (overflowingFloat.valid() || !hasCode(overflowingFloat, "VSEMA141"))
        return fail("non-finite or out-of-range f64 literal is rejected");

    std::cout << "Volt Basic semantic tests: PASS\n";
    return 0;
}
