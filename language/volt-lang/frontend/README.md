# Volt Basic Parser

`BasicParser` consumes the shared `volt::frontend::Lexer` token stream and returns an owned `AstProgram` plus structured diagnostics. It uses the shared AST model and runs structural AST validation before reporting a successful parse.

## Grammar implemented by this parser milestone

- Optional `module Qualified.Name;`
- Zero or more `import Qualified.Name [as Alias];`
- Top-level `constant` and `variable` declarations
- `function name(parameter: type, ...) returns type { ... }`
- `@main` with an optional block
- Blocks, `return`, declarations, assignments, `if/else`, and `while`
- Integer, boolean and string literals; identifiers; unary `+`, `-`, `not`; arithmetic, comparison and logical operators
- Function calls, member access, array literals and index syntax

## AST conventions

- `ModuleDecl.value` stores the qualified module name.
- `ImportDecl.value` stores the imported qualified name; an optional first child stores its alias.
- `FunctionDecl.value` stores the function name. Parameter children precede the result `TypeExpr`, followed by the function `BlockStmt`.
- `ConstantDecl` and `VariableDecl` store their declared name. An optional `TypeExpr` child precedes an initializer expression.
- `IfStmt` children are condition, then block, and optional else block. `WhileStmt` children are condition and body block.

## Diagnostics and limitations

Parser failures use `VPARSE001`; structural AST failures retain the `VAST` diagnostic codes. The parser reports the first syntax error in a source file and preserves the partial AST for inspection. It does not yet implement the complete Volt grammar, address-alias syntax, records, generic types, pattern matching, break/continue statements, or recovery that continues after multiple syntax errors. The dedicated address-alias compiler path remains separate.
