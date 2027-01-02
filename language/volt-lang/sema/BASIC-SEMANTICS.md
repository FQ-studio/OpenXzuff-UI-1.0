# Volt Basic Semantic Analysis

`BasicSemanticAnalyzer` validates the shared Basic AST using the existing Volt semantic type and scope infrastructure.

## Implemented checks

- Built-in scalar types: `void`, `bool`, signed/unsigned integers, `f32`, `f64`, and `string`.
- Function signature collection before body analysis, parameter types, argument count and argument compatibility.
- Global and lexical-scope declarations, duplicate names, unknown identifiers, and shadowing in nested scopes.
- Constant immutability and assignment compatibility for variables.
- Initializer and return-type compatibility.
- Numeric arithmetic and comparison operands; boolean logical operands and control-flow conditions.
- Exactly one `@main` for executable modules.
- `break` and `continue` are accepted only while analyzing a `while` body; nested `if` blocks preserve the enclosing loop context.

## Diagnostics

Diagnostics use stable `VSEMA` codes. Imported member calls whose qualifier matches an import are accepted with warning `VSEMA201`; their external signatures are not checked because module resolution and imported symbol metadata are not implemented.

## Backend boundary

Semantic acceptance is not automatically code-generation support. The AST-to-CFG lowering path handles initialized `i32` and `bool` locals, integer arithmetic including `%`, all six `i32` comparison operators, bool literal equality/inequality, `if/else`, `while`, `break`, `continue`, and SSA `phi` merges. Bool local assignments and bool-valued branch conditions are supported; branch conditions lower short-circuit `and`/`or`/`not`. The RV64IM CFG backend emits machine code for this subset, and the production compiler/checker use it for single-`@main` Basic programs with runtime locals and control flow. Logical operators are not yet supported as standalone bool-valued expressions outside branch conditions. Functions/modules and constant-expression-only entry points still use the earlier linear pipeline. Arrays, indexing, record/member type resolution, external function ABI lowering, and full runtime semantics require further implementation.
