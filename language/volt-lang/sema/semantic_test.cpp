#include "semantic.hpp"

#include <cassert>
#include <iostream>

using namespace volt::sema;

int main() {
    DiagnosticBag diagnostics;
    ScopeStack scopes;

    assert(scopes.depth() == 1);
    assert(scopes.declare({"score", SymbolKind::Variable, {TypeKind::I32}, {"test.xl", 1, 1}, true}, diagnostics));
    assert(scopes.lookup("score") != nullptr);
    assert(scopes.lookup("score")->type.kind == TypeKind::I32);

    assert(!scopes.declare({"score", SymbolKind::Variable, {TypeKind::I32}, {"test.xl", 2, 1}, true}, diagnostics));
    assert(diagnostics.errorCount() == 1);

    scopes.push();
    assert(scopes.depth() == 2);
    assert(scopes.declare({"score", SymbolKind::Variable, {TypeKind::I64}, {"test.xl", 3, 1}, true}, diagnostics));
    assert(scopes.lookup("score")->type.kind == TypeKind::I64);
    assert(scopes.pop());
    assert(scopes.lookup("score")->type.kind == TypeKind::I32);
    assert(!scopes.pop());

    assert(canImplicitlyConvert({TypeKind::I8}, {TypeKind::I32}));
    assert(!canImplicitlyConvert({TypeKind::I32}, {TypeKind::I8}));
    assert(!canImplicitlyConvert({TypeKind::U32}, {TypeKind::I64}));

    Symbol immutable{"limit", SymbolKind::Constant, {TypeKind::I32}, {}, false};
    assert(!isAssignable(immutable, {TypeKind::I32}, diagnostics));
    assert(diagnostics.errorCount() == 2);

    Symbol mutableValue{"count", SymbolKind::Variable, {TypeKind::I64}, {}, true};
    assert(isAssignable(mutableValue, {TypeKind::I32}, diagnostics));
    assert(!isAssignable(mutableValue, {TypeKind::String}, diagnostics));
    assert(diagnostics.errorCount() == 3);

    std::cout << "Volt semantic core tests: PASS\n";
    return 0;
}
