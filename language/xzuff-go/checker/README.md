# Volt Lang Coder Checker

`volt-check` is a standalone static checker for the currently implemented Volt Lang source subset. It is intentionally honest about the current grammar: it does not pretend to validate language features that the compiler does not yet support.

## Checks performed

- Required `@main` entry point; accepts the shorthand `@main` (implicit `i32`, exit value `0`) or an optional block with an explicit integer return.
- Missing, duplicated, reordered, or trailing tokens.
- Signed i32 literal range.
- Invalid characters and malformed integer literals.
- Source file read errors.
- Optional machine-readable JSON output for editors and CI.

## Build and use

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
./build/volt-check language/xzuff-go/tests/return_42.xl
./build/volt-check --json language/xzuff-go/tests/return_42.xl
```

Exit status is 0 when the source passes, 1 when diagnostics are reported, and 2 for command-line or I/O errors.

## CLI integration

The user-facing command is `volt check` from a project directory containing `volt.project` and `src/main.xl`. The CLI calls the sibling `volt-check` executable. `volt build` runs the checker before compiling; `volt run` is reserved for test runs and does not build.

## Current limitation

This checker currently shares the compiler's narrow parser rules, not a full language grammar. It does **not** yet implement ownership, borrow-conflict, lifetime, or general type analysis. Do not describe it as Rust-equivalent until those analyses and regression tests are implemented. The next step is to expand a shared frontend/AST and add semantic checks without making the compiler and checker grammar drift apart.
