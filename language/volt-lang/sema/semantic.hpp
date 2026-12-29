#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace volt::sema {

struct SourceLocation {
    std::string file;
    std::size_t line = 1;
    std::size_t column = 1;
};

enum class TypeKind : std::uint8_t {
    Invalid, Void, Bool, I8, I16, I32, I64, U8, U16, U32, U64,
    F32, F64, String
};

struct Type {
    TypeKind kind = TypeKind::Invalid;
    [[nodiscard]] bool valid() const noexcept { return kind != TypeKind::Invalid; }
    [[nodiscard]] bool isInteger() const noexcept;
    [[nodiscard]] bool isSignedInteger() const noexcept;
    [[nodiscard]] bool isNumeric() const noexcept;
    [[nodiscard]] bool isScalar() const noexcept;
    friend bool operator==(Type, Type) = default;
};

[[nodiscard]] std::string_view typeName(Type type) noexcept;

enum class SymbolKind : std::uint8_t {
    Variable, Constant, Function, Parameter, Type, Module
};

struct Symbol {
    std::string name;
    SymbolKind kind = SymbolKind::Variable;
    Type type{};
    SourceLocation location{};
    bool mutableValue = true;
};

struct Diagnostic {
    enum class Severity : std::uint8_t { Note, Warning, Error };
    Severity severity = Severity::Error;
    std::string code;
    std::string message;
    SourceLocation location{};
};

class DiagnosticBag {
public:
    void report(Diagnostic diagnostic);
    void error(std::string code, std::string message, SourceLocation location = {});
    void warning(std::string code, std::string message, SourceLocation location = {});
    [[nodiscard]] const std::vector<Diagnostic>& all() const noexcept { return diagnostics_; }
    [[nodiscard]] std::size_t errorCount() const noexcept { return errors_; }
    [[nodiscard]] bool hasErrors() const noexcept { return errors_ != 0; }
private:
    std::vector<Diagnostic> diagnostics_;
    std::size_t errors_ = 0;
};

// A lexical scope stack. Declarations are unique within one scope; inner scopes
// may shadow outer declarations. Lookup always resolves the nearest declaration.
class ScopeStack {
public:
    ScopeStack();
    void push();
    bool pop();
    [[nodiscard]] std::size_t depth() const noexcept { return scopes_.size(); }
    [[nodiscard]] bool declare(Symbol symbol, DiagnosticBag& diagnostics);
    [[nodiscard]] const Symbol* lookup(std::string_view name) const noexcept;
    [[nodiscard]] const Symbol* lookupCurrent(std::string_view name) const noexcept;
private:
    std::vector<std::unordered_map<std::string, Symbol>> scopes_;
};

[[nodiscard]] bool canImplicitlyConvert(Type from, Type to) noexcept;
[[nodiscard]] bool isAssignable(const Symbol& target, Type valueType,
                                DiagnosticBag& diagnostics,
                                SourceLocation location = {});

} // namespace volt::sema
