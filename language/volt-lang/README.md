# Volt Lang

**Volt Lang is Xzuff Go under its new official name.** It is the same programming language and the same continuing compiler project—not a separate language, rewrite, or replacement compiler.

- Previous name: Xzuff Go
- Current name: Volt Lang
- Existing compiler, lexer, parser and RV64 backend: retained and extended.
- Existing source-language design: continued under the Volt Lang name.
- Current Volt source extension: `.xl`.
- Current Volt executable extension: `.exl` (using the existing Gravity Kernel executable payload/ABI).
- `.xgo` is not a Volt source format; projects must use `.xl`.
- Volt projects emit `.exl` executable files.

## Language sections

1. **Volt Lang Basic** — the core syntax and general-purpose programming facilities.
2. **Volt Lang AI** — the AI-oriented syntax defined by the language author.
3. **Volt Lang Hardware** — the hardware/RTL syntax defined by the language author, including the SystemVerilog `.sv` generation target.
4. **Volt Lang Game** — the game-development language section for 2D, 2.5D and 3D, specified in [GAME-SYNTAX-0.2.md](GAME-SYNTAX-0.2.md).

The preserved Hardware declarations are recorded in [HARDWARE-SYNTAX-REFERENCE.md](HARDWARE-SYNTAX-REFERENCE.md). The RTL output contract is SystemVerilog `.sv` only. The AI syntax must retain the author's accepted specification; no replacement syntax is to be invented.

## Preservation rules

- Do not rewrite the user's existing Basic, AI or Hardware syntax when adding the Game section.
- Continue the existing compiler/frontend and RV64 backend as Volt Lang's compiler/frontend and backend.
- Volt Lang is the sole current language identity; `.xgo` source files and old Xzuff Go CLI aliases are not supported.
- Treat syntax not accepted by the compiler as a specification, not an implemented feature.

## Current implementation boundary

The existing compiler is a deliberately narrow native-code milestone. It currently accepts only:

```volt
@main
```

`@main` is a complete entry-point declaration: its return type is implicitly `i32` and its default exit value is `0`. A custom exit value can be supplied with `@main { return 42; }`.

It emits Gravity Kernel RV64 executable payloads; Volt projects use the `.exl` filename extension with the existing Gravity Kernel executable payload/ABI. The wider Basic syntax catalogue and AI/Hardware language sections are not fully implemented. Volt Lang Game has an initial standalone syntax parser/validator and a `volt game check` command; scene execution, rendering, asset import, physics and game packaging are not implemented yet. The AI and Hardware sections must be integrated from their author-defined specifications without inventing replacement syntax.

## Development sequence

1. Preserve the existing compiler and all working tests as the Volt Lang codebase.
2. Apply the Volt Lang name consistently to documentation, CLI and project metadata without breaking compatibility.
3. Preserve the existing Basic, AI and Hardware specifications.
4. Extend the shared lexer/parser and diagnostics.
5. Add Hardware parsing and SystemVerilog `.sv` generation using the preserved author syntax; integrate the accepted AI syntax without redesign.
6. Extend the initial Volt Lang Game parser/validator into complete AST and semantic analysis.
7. Implement the Game runtime in stages: 2D, 2.5D, then 3D.
8. Run the full existing CI suite plus Volt-specific conformance and end-to-end game tests.

## Compiler and VCook

**Volt Compiler is the compiler. VCook is only its nickname**—not a separate compiler, build system, executable or product. The repository builds one compiler executable: `volt-compiler`.

The current compiler milestone is deliberately limited:
- Lexer and parser for the implemented `@main` entry-point subset.
- Expression-tree AST, `i32` entry-point/type checks, typed operation IR and IR verification for compile-time integer expressions.
- RV64IM instruction selection for integer constants, unary negation, addition, subtraction, multiplication and division; arithmetic is emitted as machine instructions rather than replaced by a folded constant.
- Typed IR builder with checked SSA value construction, type-safe operands and explicit function termination.
- Deterministic textual IR formatter for debugging and diagnostics.
- Typed-IR optimization pipeline: common subexpression elimination (CSE), dead code elimination (DCE) and constant folding, with verification before and after optimization.
- Linear-scan register allocation uses live intervals and reuses registers after last use.
- Stack spilling/reloading handles register pressure using an aligned stack frame; the current spill-frame limit is 2032 bytes.
- Implicit `i32` return type and default exit value `0`.
- Compile-time signed `i32` return expressions.
- Validation of the implemented `@address_alias` declarations.
- RV64 Gravity Kernel ABI v1 code generation and `.exl` executable emission.
- `--check`, `--target`, `--emit=exl`, `-o`, `--help`, `--version` and target listing.

This is a working compiler foundation, **not** Clang/GCC feature parity. Volt Basic, Volt AI, Volt Hardware and Volt Game still require their complete author-defined syntax, semantic analysis, IR, code generation and runtime integrations. See [TOOLCHAIN-STATUS.md](TOOLCHAIN-STATUS.md) for the implementation boundary and engineering roadmap.


## Volt plugin SDK

Volt Compiler and Coder Checker include a versioned in-process plugin host with a C ABI v1 adapter and native shared-library loader. The SDK and lifecycle contract are documented in [plugin/README.md](plugin/README.md). Both tools accept repeatable `--plugin <module-path>` options. Dynamic modules execute with compiler-process privileges: the loader is not a sandbox, and signature/provenance verification is not implemented.


## Basic if/else compiler subset

Volt Compiler now parses and semantically checks the bounded Basic `if/else` form, lowers it to verified CFG IR, folds a compile-time constant condition, and emits an `.exl` executable for the selected returning arm. This does not yet provide runtime branch instructions or general CFG-to-RV64 lowering.

## Volt project source syntax

The project CLI supports the accepted `volt create project named "My Project"` form and creates `src/main.vl` with the preserved `@main` imports/export and `@code { print("Hello World") }` structure. `volt check` validates this project syntax. `volt run` executes the supported string-literal `print(...)` statements through a bounded host runner. This is not native execution; `volt build` still reports that native `.exl` code generation for this form is pending.

## Volt Hardware syntax parser

The preserved Hardware declarations in [HARDWARE-SYNTAX-REFERENCE.md](HARDWARE-SYNTAX-REFERENCE.md) now have an initial `.vl` parser and cross-file validator for `import volt_hardware`, `include`, RAM/STORAGE `make` declarations, and `chip` / `use` composition. This is syntax and reference validation only. It does not generate SystemVerilog or invent pin maps, bus protocols, timing constraints, or memory behavior; those semantics must be specified before RTL generation can be implemented correctly.

## Volt Basic parser and semantic analysis

The shared frontend parser and semantic checker are now built as `volt-basic-frontend` and `volt-basic-sema`. The parser handles module/import declarations, functions, typed declarations, control-flow syntax and expressions. The semantic pass validates built-in scalar types, scopes, function calls, return types, mutability and boolean conditions. Coder Checker uses this pipeline for Basic source files.

The current compiler backend is still narrower than the parser and semantic checker: support for parsing and checking a construct is not a claim that RV64 code generation supports it.


## Control-flow graph IR milestone

- Added a separate CFG-based SSA IR model with explicit basic blocks and branch/conditional-branch/return terminators.
- Added integer arithmetic, comparisons and phi instructions.
- Added verification for unique SSA definitions, typed operands, block reachability, branch targets, terminators, phi predecessor sets and dominance.
- Added a checked CFG builder and deterministic textual formatter.
- Added diamond-control-flow regression tests, including malformed branch, phi and terminator rejection.
- Backend boundary: the current RV64 code generator still consumes the existing linear entry-point IR; CFG IR construction and verification do not yet imply CFG machine-code emission.
