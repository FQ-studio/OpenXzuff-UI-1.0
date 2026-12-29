#include "semantic.hpp"

#include <limits>
#include <utility>

namespace volt::sema {

bool Type::isInteger() const noexcept {
    switch (kind) {
    case TypeKind::I8: case TypeKind::I16: case TypeKind::I32: case TypeKind::I64:
    case TypeKind::U8: case TypeKind::U16: case TypeKind::U32: case TypeKind::U64:
        return true;
    default: return false;
    }
}

bool Type::isSignedInteger() const noexcept {
    return kind == TypeKind::I8 || kind == TypeKind::I16 ||
           kind == TypeKind::I32 || kind == TypeKind::I64;
}

bool Type::isNumeric() const noexcept {
    return isInteger() || kind == TypeKind::F32 || kind == TypeKind::F64;
}

bool Type::isScalar() const noexcept {
    return isNumeric() || kind == TypeKind::Bool;
}

std::string_view typeName(Type type) noexcept {
    switch (type.kind) {
    case TypeKind::Void: return "void";
    case TypeKind::Bool: return "bool";
    case TypeKind::I8: return "i8";
    case TypeKind::I16: return "i16";
    case TypeKind::I32: return "i32";
    case TypeKind::I64: return "i64";
    case TypeKind::U8: return "u8";
    case TypeKind::U16: return "u16";
    case TypeKind::U32: return "u32";
    case TypeKind::U64: return "u64";
    case TypeKind::F32: return "f32";
    case TypeKind::F64: return "f64";
    case TypeKind::String: return "string";
    case TypeKind::Invalid: default: return "<invalid>";
    }
}

void DiagnosticBag::report(Diagnostic diagnostic) {
    if (diagnostic.severity == Diagnostic::Severity::Error) ++errors_;
    diagnostics_.push_back(std::move(diagnostic));
}

void DiagnosticBag::error(std::string code, std::string message, SourceLocation location) {
    report({Diagnostic::Severity::Error, std::move(code), std::move(message), std::move(location)});
}

void DiagnosticBag::warning(std::string code, std::string message, SourceLocation location) {
    report({Diagnostic::Severity::Warning, std::move(code), std::move(message), std::move(location)});
}

ScopeStack::ScopeStack() { scopes_.emplace_back(); }

void ScopeStack::push() { scopes_.emplace_back(); }

bool ScopeStack::pop() {
    if (scopes_.size() <= 1) return false;
    scopes_.pop_back();
    return true;
}

bool ScopeStack::declare(Symbol symbol, DiagnosticBag& diagnostics) {
    if (symbol.name.empty()) {
        diagnostics.error("VSEMA001", "declaration name cannot be empty", symbol.location);
        return false;
    }
    auto& current = scopes_.back();
    if (current.contains(symbol.name)) {
        diagnostics.error("VSEMA002", "duplicate declaration of '" + symbol.name + "'", symbol.location);
        return false;
    }
    if (!symbol.type.valid()) {
        diagnostics.error("VSEMA003", "declaration '" + symbol.name + "' has an invalid type", symbol.location);
        return false;
    }
    current.emplace(symbol.name, std::move(symbol));
    return true;
}

const Symbol* ScopeStack::lookup(std::string_view name) const noexcept {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        const auto found = scope->find(std::string(name));
        if (found != scope->end()) return &found->second;
    }
    return nullptr;
}

const Symbol* ScopeStack::lookupCurrent(std::string_view name) const noexcept {
    const auto found = scopes_.back().find(std::string(name));
    return found == scopes_.back().end() ? nullptr : &found->second;
}

bool canImplicitlyConvert(Type from, Type to) noexcept {
    if (!from.valid() || !to.valid()) return false;
    if (from == to) return true;
    if (from.kind == TypeKind::Invalid || to.kind == TypeKind::Invalid) return false;
    // This conservative core permits only widening within the same numeric family.
    // Language-specific conversion rules must be supplied by the accepted Volt spec.
    const auto rank = [](TypeKind kind) -> int {
        switch (kind) {
        case TypeKind::I8: case TypeKind::U8: return 1;
        case TypeKind::I16: case TypeKind::U16: return 2;
        case TypeKind::I32: case TypeKind::U32: case TypeKind::F32: return 3;
        case TypeKind::I64: case TypeKind::U64: case TypeKind::F64: return 4;
        default: return 0;
        }
    };
    const bool sameFamily = (from.isSignedInteger() && to.isSignedInteger()) ||
        (from.isInteger() && !from.isSignedInteger() && to.isInteger() && !to.isSignedInteger()) ||
        (from.kind == TypeKind::F32 && to.kind == TypeKind::F64);
    return sameFamily && rank(from.kind) < rank(to.kind);
}

bool isAssignable(const Symbol& target, Type valueType, DiagnosticBag& diagnostics,
                  SourceLocation location) {
    if (!target.mutableValue || target.kind == SymbolKind::Constant) {
        diagnostics.error("VSEMA004", "cannot assign to immutable symbol '" + target.name + "'", std::move(location));
        return false;
    }
    if (!canImplicitlyConvert(valueType, target.type)) {
        diagnostics.error("VSEMA005", "cannot assign value of type '" +
            std::string(typeName(valueType)) + "' to '" + target.name +
            "' of type '" + std::string(typeName(target.type)) + "'", std::move(location));
        return false;
    }
    return true;
}

} // namespace volt::sema
