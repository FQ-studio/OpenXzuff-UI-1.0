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

The compiler is a deliberately bounded native-code implementation, not a complete Volt Lang compiler. It supports the constant-expression `@main` path and a separate runtime CFG subset for one `@main` entry point plus directly called function definitions.

The runtime CFG subset includes initialized mutable `i32` and `bool` locals, immutable `constant` declarations, assignments to mutable locals, integer arithmetic including remainder, all six scalar comparisons, short-circuit `and`/`or`/`not` branch conditions, `if/else`, `while`, `break`, `continue`, nested loops, lexical shadowing in nested blocks, bool-valued branch conditions and standalone short-circuit bool expressions with SSA phi merges, and `i32` returns. It also supports direct Volt Basic function calls through a linked RV64IM ABI module: the first eight `i32` arguments use `a0`–`a7`, additional arguments use the caller's 16-byte-aligned outgoing stack area, return values use `a0`, call sites use `jal`, non-entry functions return with `jalr`, and functions that make nested calls preserve `ra` in an aligned stack slot. Function CFGs are emitted and linked together, including recursive direct calls. The current function ABI supports `i32` parameters and `i32` results, bounded by the 2032-byte stack-frame and RV64 immediate-offset limits; aggregates, floating-point ABI, external symbols and full language runtime semantics remain incomplete. Volt Compiler lowers the supported subset through verified SSA CFG and RV64IM code generation; Volt Checker runs the same AST-to-CFG validation. The current CFG backend uses stack-slot SSA storage, edge-specific phi copies and a 2032-byte stack-frame limit. Modules, arrays, strings, full runtime semantics and the complete Basic grammar remain incomplete.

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
- Lexer and parser for the implemented `@main` entry-point and bounded Basic subset.
- Expression-tree AST, `i32` entry-point/type checks, typed linear IR for constant expressions, and verified SSA CFG lowering for runtime locals and supported control flow.
- RV64IM instruction selection for the existing linear arithmetic path and the CFG path, including constants, unary negation, addition, subtraction, multiplication, division, remainder, comparisons, conditional branches, jumps and integer returns.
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

Volt Compiler and Coder Checker include a versioned in-process plugin host. The SDK and lifecycle contract are documented in [plugin/README.md](plugin/README.md). The host currently supports statically linked trusted C++ plugins, version checks, deterministic event dispatch and structured diagnostics. It does not yet load arbitrary `.so` or DLL files.


## Volt Basic parser and semantic analysis

The shared frontend parser and semantic checker are now built as `volt-basic-frontend` and `volt-basic-sema`. The parser handles module/import declarations, functions, typed declarations, control-flow syntax and expressions, including `break` and `continue` statements. Semantic analysis validates built-in scalar types, scopes, function calls, return types, mutability, boolean conditions, and rejects loop-control statements used outside a `while` loop. Function definitions, direct calls, recursion and the supported integer ABI are connected to CFG lowering and RV64IM code generation. Coder Checker runs the same CFG validation for the supported entry/function subset. The parser and semantic checker still accept constructs beyond the backend boundary: successful parsing/checking is not a claim that every accepted construct can be emitted as RV64 code.


## Control-flow graph IR milestone

- Added a separate CFG-based SSA IR model with explicit basic blocks and branch/conditional-branch/return terminators.
- Added integer arithmetic, comparisons and phi instructions.
- Added verification for unique SSA definitions, typed operands, block reachability, branch targets, terminators, phi predecessor sets and dominance.
- Added a checked CFG builder and deterministic textual formatter.
- Added diamond-control-flow regression tests, including malformed branch, phi and terminator rejection.
- RV64IM CFG backend emits stack-slot SSA values, conditional/unconditional branches, edge-specific phi parallel copies and signed remainder for the documented integer subset.
- Volt Compiler packages linked CFG-generated code in Gravity `.exl` v1 for one `@main` entry point and its supported directly called functions.
- Backend boundary: imported/external functions, aggregate and floating-point ABI, register allocation across CFG, full type coverage and full runtime semantics remain unimplemented.
