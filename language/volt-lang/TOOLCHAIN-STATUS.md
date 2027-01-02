# Volt Compiler (VCook nickname) — Toolchain Status

**Release track:** 0.2.0-dev  
**Identity:** Volt Compiler is the single compiler; VCook is its nickname.  
**Status:** Early RV64 native-code foundation.

## One compiler, one executable

- Official tool name: **Volt Compiler**
- Nickname: **VCook**
- Built executable: `volt-compiler`
- Source extension: `.xl`
- Gravity Kernel executable extension: `.exl`

VCook is not a separate build system, compiler driver, project manager or second executable. Do not add a standalone `vcook` target.

## Implemented compiler functionality

- C++20 compiler executable built through the repository's CMake project.
- Lexer with source line/column tracking and comments.
- Parser for the implemented `@main` subset, including constant `i32` arithmetic with precedence, unary signs and parentheses.
- Compile-time validation for division by zero and signed `i32` arithmetic overflow.
- Explicit expression-tree AST nodes for integer literals, unary negation, addition, subtraction, multiplication and division.
- Semantic `i32` checks for the entry point and expression tree.
- Volt Basic frontend parses `break` and `continue` statements and semantic analysis rejects their use outside a `while` loop. The AST-to-CFG lowerer and RV64IM CFG backend now compile the supported `@main` runtime-control-flow subset with typed `i32` and `bool` locals, bool-valued branch conditions, lexical shadowing across nested blocks and scope-safe loop exits; this does not imply full language or backend coverage.
- Typed SSA-like IR instruction sequence with `i32` constant, negate, add, subtract, multiply and divide operations.
- Type-checked IR construction API with monotonic SSA value IDs, operand validation, explicit return termination and verified function finalization.
- Deterministic textual IR formatter for constants, arithmetic operations and value/void returns, with regression tests for construction failures and output stability.
- Shared frontend-AST to typed-IR lowering bridge for the currently represented `@main`/block/return shape, integer literals, unary signs and `+`, `-`, `*`, `/`; lowering validates AST structure and returns only verifier-approved IR. The production `volt-compiler` and `volt-check` now consume this shared lowering before RV64 code generation; backend optimization remains a separate pass.
- IR structural verifier checks instruction types, definition-before-use ordering and the return-value reference.
- Constant IR evaluator performs signed `i32` overflow and division-by-zero checks; current source expressions remain compile-time constants.
- Verified typed-IR optimizer with common subexpression elimination (including commutative add/multiply matching), dead code elimination from the return-value dependency graph, and signed `i32` constant folding. The optimizer verifies IR before and after each complete pass pipeline.
- RV64 code generation lowers each verified IR instruction to RV64IM machine instructions; arithmetic operations are emitted as actual instructions instead of being replaced by the folded constant.
- Linear-scan register allocation uses IR live intervals and reuses registers after last use.
- When register pressure exceeds the 23-register pool, the allocator spills values to an aligned stack frame and reloads them for later operations; x30/x31 are reserved as reload scratch registers.
- The current spill frame is limited to 2032 bytes; advanced register coalescing, rematerialization and callee-save handling are not implemented.
- Multiply and divide currently use the RISC-V M extension; the selected target CPU must implement RV64IM.
- Implicit `i32` return type; an empty `@main` returns 0.
- Constant signed `i32` return expressions using `+`, `-`, `*`, `/`, unary `+`/`-` and parentheses, with range validation.
- `@address_alias` declaration validation, including duplicate, unknown and circular alias checks.
- RV64IM instruction emission for constant loads, integer negate, add, subtract, multiply and divide, followed by the Gravity exit syscall sequence.
- Gravity Kernel ABI v1 `.exl` header and payload emission.
- CLI options: `--help`, `--version`, `--print-targets`, `--target`, `--emit=exl`, `--check` and `-o`.
- Host-side unit and end-to-end tests for the currently supported subset, including AST-to-IR operation-order checks, operator precedence, parenthesized arithmetic, unary-negative returns, multiplication/division machine-code checks and a high-register-pressure test that verifies spill stores and reloads.

## Not implemented yet

The current frontend is not a complete implementation of Volt Lang. The legacy linear IR path still handles the constant-expression entry-point subset; Basic programs with one `@main`, supported `i32`/`bool` locals, control flow and directly called function definitions now use the verified CFG-to-RV64IM path. The linked function subset includes recursion and the bounded RV64 integer ABI, including stack-passed arguments beyond `a0`–`a7`. General runtime expressions beyond that subset and full language/runtime support remain incomplete. In particular, do not claim the following are finished:

- Full Volt Basic grammar, modules, functions, variables, expressions, generics and standard library.
- Full Volt AI syntax, model/data APIs, training and inference runtime.
- Full Volt Hardware syntax, register/MMIO semantics, driver ABI and SystemVerilog generation.
- Full Volt Game syntax integration, 2D/2.5D/3D runtime, renderer, physics and packaging.
- General-purpose typed intermediate representation (IR), full type checker, expression/type system and module/name resolution. The current AST/IR pipeline covers the constant-expression entry-point path plus a bounded CFG subset with one entry point and directly called local functions; it does not yet cover general imported modules or the full Basic language.
- General RV64 instruction selection, register coalescing, rematerialization, full calling conventions, object files, relocations and linking.
- Advanced optimization passes such as loop transformations, inlining, vectorization and target-aware instruction scheduling; debug information, formatter, linter, debugger and language server.
- Self-hosting Volt Compiler implementation in Volt itself.

## Roadmap toward a production-grade compiler

1. **Language frontend:** unify the lexer/parser and build a complete AST for the author's existing Basic, AI, Hardware and Game syntax without inventing replacement grammar.
2. **Semantic analysis:** name resolution, scopes, type checking, diagnostics and compile-time validation.
3. **Intermediate representation:** typed, target-independent IR with verifier and deterministic serialization.
4. **RV64 backend:** instruction selection, register allocation, ABI/calling-convention implementation, relocatable object emission and linker integration.
5. **Optimization:** extend the initial CSE/DCE/constant-folding pipeline with target-aware passes, optimization levels and performance regression tests.
6. **Volt Basic:** implement the full core language and standard library.
7. **Volt AI:** integrate the accepted AI syntax and local model/data execution interfaces.
8. **Volt Hardware:** implement the accepted Hardware syntax, safe MMIO/DMA/interrupt abstractions and SystemVerilog output where specified.
9. **Volt Game:** implement the accepted Game syntax and 2D, 2.5D and 3D runtime/build pipeline.
10. **Developer experience:** diagnostics, formatter, linter, debugger metadata, package/dependency handling and language-server support.
11. **Self-hosting:** progressively rewrite compiler components in Volt and validate bootstrap builds.
12. **Conformance:** comprehensive positive/negative tests, reproducible builds, cross-compilation and real RV64 hardware validation.

Clang/GCC comparability is a long-term quality target measured by language coverage, correctness, generated-code quality, diagnostics, optimization, portability and ecosystem support—not by naming or command count.


## Plugin host milestone

- Added the C++20 standard-library-only plugin SDK under `language/volt-lang/plugin`.
- Versioned host API 1.0 with deterministic registration order, duplicate-name rejection, API compatibility checks, and a registry freeze point.
- Compiler and Coder Checker dispatch plugin lifecycle events after parsing, after semantic analysis, before and after typed-IR lowering, and around code generation in compiler mode.
- Structured plugin diagnostics support Note, Warning and Error; plugin exceptions are contained and converted into host diagnostics.
- Host contract tests cover registration, API mismatch, duplicate names, dispatch order, diagnostics, exception containment and registry freezing.
- End-to-end compiler plugin lifecycle coverage is being added to ensure a statically linked test plugin receives real compiler events.
- Scope limitation: this is a trusted in-process C++ plugin API. Dynamic shared-library loading, a stable cross-toolchain binary ABI, plugin sandboxing and signature verification are not implemented.


## Volt Basic frontend and semantic-analysis milestone

- Added shared AST node kinds for modules, imports, typed declarations, assignments, conditionals, loops, functions, parameters, and type expressions.
- Added `BasicParser` over the shared lexer. It parses module/import declarations, constants, variables, typed functions, `@main`, blocks, returns, assignments, `if/else`, `while`, unary/binary expressions, calls, member access and array syntax.
- Added typed semantic analysis for built-in scalar types, lexical scopes, declarations, immutable constants, assignment compatibility, function signatures and arguments, return values, and boolean control-flow conditions.
- The module resolver now extracts exported function names, parameter types and result types into each resolved module record.
- Semantic analysis accepts imported function interfaces, validates imported call arity and argument types, and returns the declared imported result type. A bridge converts resolved module exports plus import aliases into semantic interfaces, and both compiler/checker semantic-analysis paths inject those interfaces before lowering; calls without a loaded interface retain an explicit warning.
- Imported interface regression tests cover alias resolution, valid calls, wrong argument types and wrong argument counts.
- Coder Checker end-to-end fixtures now resolve a real `Math.Basic` source module and verify a valid imported call while rejecting wrong argument types and argument counts.
- Imported module ASTs are retained by the resolver. CFG lowering now compiles imported function bodies into the same module under stable qualified symbols, maps source import aliases to those symbols, and RV64 module code generation resolves imported calls internally. The CFG regression suite covers import resolution through machine-code emission.
- Integrated the extended parser and semantic pass into Coder Checker for Basic sources. The existing narrow parser remains active for the address-alias source form and legacy expression-only path.
- Added parser, semantic-analysis, and Coder Checker end-to-end regression tests.
- Latest Volt Toolchain CI on commit `c3be7a4`: 54/54 CTest tests passed. VisionFive 2 Kernel Readiness also passed. Runtime/OS/3D validation remains in progress.
- The compiler backend emits executable RV64IM for the documented entry/function CFG subset (initialized `i32`/`bool` locals, assignments, supported arithmetic/comparisons, short-circuit branch conditions, `if/else`, `while`, `break`, `continue`, `i32` returns, direct local calls and recursion). The integer ABI passes the first eight arguments in `a0`–`a7` and further arguments in an aligned caller stack area; the callee reads those arguments from its incoming stack area. Function results use `a0`; non-entry functions return with `jalr`, and non-leaf functions preserve `ra`. The current stack-frame limit is 2032 bytes. Other parsed constructs—including imported calls, arrays and member access—are not thereby supported by code generation.


## Versioned C plugin ABI milestone

- Added a C-compatible version 1.0 plugin descriptor and host callback table using fixed-width integers, opaque context pointers, pointer/length strings and function pointers.
- Added a C++ adapter that registers C ABI descriptors through the existing deterministic plugin registry.
- Host diagnostics are copied into the compiler context; invalid severities, malformed strings and nonzero callback status become structured host errors.
- Optional plugin shutdown callbacks are invoked once when the adapter is destroyed.
- Added adapter tests for descriptor validation, event mapping, diagnostic forwarding, callback failure and shutdown lifecycle.
- Dynamic shared-library loading, plugin sandboxing and provenance/signature verification remain unimplemented.


## Control-flow IR milestone

- Added `volt::ir::cfg` with basic blocks, explicit terminators, conditional branches, comparisons and SSA phi nodes.
- Added a CFG verifier with control-flow reachability, dominance checks, typed operand validation and exact phi/predecessor validation.
- Added a checked builder and deterministic formatter, with a diamond CFG regression suite.
- Added deferred SSA phi-input completion and a separate AST-to-CFG lowerer for `i32` locals, arithmetic including remainder, `==`/`!=`/`<`/`<=`/`>`/`>=` conditions, `if/else`, `while`, `break`, `continue`, nested loops and integer returns.
- Added CFG lowering tests for branch merges, loop-carried values, nested loop targets, all scalar comparisons, bool literal equality, short-circuit conditions, the minimum signed i32 literal and semantic rejection of invalid loop control.
- Short-circuit `and`/`or`/`not` lower both as branch conditions and as standalone bool-valued `i1` expressions with SSA phi merges, alongside all six scalar comparisons. Local immutable `constant` declarations lower to SSA values and remain protected from assignment by semantic analysis.
- Added a separate RV64IM CFG code generator for i32/i1 values, signed division/remainder, stack-slot SSA storage, edge-specific phi parallel copies, conditional/unconditional branches and i32 returns. Large signed i32 constants use LUI+ADDIW so their 32-bit sign-extended values are preserved; unsupported value types and oversized stack frames fail with explicit diagnostics.
- The CFG code generator is covered by machine-word emission tests and is wired into the production compiler/checker for supported Basic entry/function programs. The compiler links the emitted RV64IM function CFGs and packages the result into the existing Gravity `.exl` v1 container; the constant-expression path retains the existing linear pipeline.


## Native dynamic plugin loading milestone

- Added a platform loader for native modules (POSIX `dlopen/dlsym/dlclose`; Windows `LoadLibrary/GetProcAddress/FreeLibrary`).
- Added registry-owned plugin lifetime so a loaded module remains mapped while the registered plugin can receive events.
- The C ABI adapter is destroyed before its module handle, ensuring the plugin shutdown callback runs while module code is still loaded.
- Added compiler and Coder Checker `--plugin` options, including repeatable module paths.
- Added a real shared-module integration test that loads multiple modules, dispatches `AfterParse`, and verifies both a normal plugin diagnostic and containment of a deliberately thrown C ABI callback exception (`VPLUGABI005`).
- The C ABI adapter reports standard callback exceptions as `VPLUGABI005`, non-standard callback exceptions as `VPLUGABI006`, and nonzero callback return statuses as `VPLUGABI004`. Shutdown callbacks are required not to throw; the host swallows shutdown exceptions during noexcept teardown.
- Security boundary: dynamic loading is for trusted in-process modules only. Sandboxing and signature/provenance verification remain unimplemented.
