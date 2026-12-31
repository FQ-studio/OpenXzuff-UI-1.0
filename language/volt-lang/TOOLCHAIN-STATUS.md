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

The current frontend is not a complete implementation of Volt Lang. Arithmetic expressions now build a real AST and typed operation IR, and the RV64 backend emits instructions for those operations. The frontend still accepts only compile-time integer expressions in the entry-point return; runtime variables and general runtime expressions are not implemented. In particular, do not claim the following are finished:

- Full Volt Basic grammar, modules, functions, variables, expressions, generics and standard library.
- Full Volt AI syntax, model/data APIs, training and inference runtime.
- Full Volt Hardware syntax, register/MMIO semantics, driver ABI and SystemVerilog generation.
- Full Volt Game syntax integration, 2D/2.5D/3D runtime, renderer, physics and packaging.
- General-purpose typed intermediate representation (IR), full type checker, expression/type system and module/name resolution. The current AST/IR pipeline covers only the constant-return entry-point subset.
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

- Added the C++20 plugin SDK under `language/volt-lang/plugin`, with deterministic registration order, duplicate-name rejection, API compatibility checks and registry freezing.
- Compiler and Coder Checker dispatch lifecycle events after parsing and semantic analysis, before and after lowering, and around compiler code generation.
- Added a versioned C ABI v1 descriptor and callback table, a C++ adapter, and a native module loader (`dlopen/dlsym` on POSIX; `LoadLibrary/GetProcAddress` on Windows).
- Both `volt-compiler` and `volt-check` accept repeatable `--plugin <module-path>` options. Loaded module ownership is retained for the registered plugin lifetime.
- Host, C ABI adapter, dynamic module, compiler and checker integration tests cover lifecycle dispatch, diagnostics, API mismatch, callback failures, exception containment and module teardown.
- Security boundary: plugins execute in-process with compiler privileges. Sandboxing and cryptographic signature/provenance verification are not implemented; only load trusted modules.


## Volt Basic frontend and semantic-analysis milestone

- Added shared AST node kinds for modules, imports, typed declarations, assignments, conditionals, loops, functions, parameters, and type expressions.
- Added `BasicParser` over the shared lexer. It parses module/import declarations, constants, variables, typed functions, `@main`, blocks, returns, assignments, `if/else`, `while`, unary/binary expressions, calls, member access and array syntax.
- Added typed semantic analysis for built-in scalar types, lexical scopes, declarations, immutable constants, assignment compatibility, function signatures and arguments, return values, and boolean control-flow conditions.
- Imported member calls are currently accepted with an explicit warning because external module resolution and imported API signature loading are not implemented.
- Integrated the extended parser and semantic pass into Coder Checker for Basic sources. The existing narrow parser remains active for the address-alias source form and legacy expression-only path.
- Added parser, semantic-analysis, and Coder Checker end-to-end regression tests.
- Latest Volt Toolchain CI on commit `c3be7a4`: 54/54 CTest tests passed. VisionFive 2 Kernel Readiness also passed. Runtime/OS/3D validation remains in progress.
- The compiler backend still emits only the existing supported RV64 entry/return subset. Parsing and checking a function, mutable local, conditional, loop, or imported call does not imply that the RV64 backend can yet generate executable code for it.


## Versioned C plugin ABI milestone

- Added a C-compatible version 1.0 plugin descriptor and host callback table using fixed-width integers, opaque context pointers, pointer/length strings and function pointers.
- Added a C++ adapter that registers C ABI descriptors through the existing deterministic plugin registry.
- Host diagnostics are copied into the compiler context; invalid severities, malformed strings and nonzero callback status become structured host errors.
- Optional plugin shutdown callbacks are invoked once when the adapter is destroyed.
- Added adapter tests for descriptor validation, event mapping, diagnostic forwarding, callback failure and shutdown lifecycle.
- Native shared-library loading is implemented through the platform loader and exposed by repeatable compiler/checker `--plugin` options.
- Security limitation: plugins execute in-process with compiler privileges; sandboxing and provenance/signature verification remain unimplemented.


## Control-flow IR milestone

- Added `volt::ir::cfg` with basic blocks, explicit terminators, conditional branches, comparisons and SSA phi nodes.
- Added a CFG verifier with control-flow reachability, dominance checks, typed operand validation and exact phi/predecessor validation.
- Added a checked builder and deterministic formatter, with a diamond CFG regression suite.
- RV64 instruction selection and register allocation have not yet been migrated to CFG IR; current native code generation remains linear.


## Constant Basic if/else compiler integration milestone

- The production compiler now consumes the shared Basic AST-to-CFG lowering path for the bounded single-`if/else` entry-point form.
- The compiler verifies the generated CFG, evaluates its supported constant condition (including arithmetic operands), selects the proven returning arm, and lowers that arm through the existing typed linear IR and RV64IM backend.
- End-to-end fixtures validate both true and false constant conditions and inspect the emitted Gravity `.exl` executable exit status.
- This is compile-time branch selection, not runtime CFG machine-code generation. Runtime conditions, mutable data flow across branches, phi lowering, nested control flow and loops remain unsupported by the RV64 backend.

## Volt project main.vl syntax milestone

- Added the accepted project source structure: `@main` with imports for `volt_lang`, `volt.ai`, `volt.hardware`, and `volt.game`, followed by `export at <path>.xl`; then `@code` with string-literal `print(...)` statements.
- Added `volt-project-check` and CLI support for `volt create project named "My Project"`, which creates `src/main.vl` and a `tests/smoke_test.vl` source.
- The project checker validates this accepted configuration form and preserves import order, export path and print strings.
- `volt run` now executes the supported string-literal `print(...)` statements through a bounded host-side project runner. This is an interpreter for the current project subset, not native RV64 code generation.
- Project imports are syntax-checked only. Installing and resolving the external `volt.ai`, `volt.hardware`, and `volt.game` libraries from `FQ-studio/Volt-Library` is not implemented; the package manifest and install-directory contract are not yet defined.
- Legacy `volt create <name>` / `.xl` project smoke coverage remains supported.
- Native `.exl` generation for the `main.vl` / `@code` form remains unimplemented and is reported explicitly by `volt build`.

## Volt Hardware parser milestone

- Added a syntax parser for the preserved `.vl` declarations: `import volt_hardware`, `include`, `make` RAM/STORAGE components, the documented Capacity/width/clock fields, the STORAGE capacity formula, and `chip` / `use` composition.
- Added cross-file validation for missing included source units, duplicate component/chip declarations, unresolved component references, duplicate uses and the required Hardware import.
- The parser preserves the author's tokens and declared units. It does not infer pins, buses, protocols, timing constraints or memory behavior.
- SystemVerilog `.sv` generation is intentionally not claimed: the preserved specification does not yet define enough electrical/RTL semantics for a meaningful synthesizable implementation.

## Basic AST-to-CFG lowering milestone

- Added a bounded lowering path for one `@main` containing one `if/else` statement with a verified conditional branch and two returning blocks.
- Conditions currently support boolean literals and all signed integer comparison operators: `==`, `!=`, `<`, `<=`, `>`, and `>=`, with constant `i32` expression operands.
- Both return arms support constant-only signed `i32` expressions: literals, unary `+` / `-`, and binary `+`, `-`, `*`, `/`.
- The lowering validates signed `i32` overflow and division by zero before emitting the CFG; the resulting function is finalized through the checked CFG builder.
- This is not general Basic code generation: mutable variables, runtime expressions, nested control flow, loops, function calls and CFG-to-RV64 instruction selection remain outside this milestone.

## Native dynamic plugin loading milestone

- Added a platform loader for native modules (POSIX `dlopen/dlsym/dlclose`; Windows `LoadLibrary/GetProcAddress/FreeLibrary`).
- Added registry-owned plugin lifetime so a loaded module remains mapped while the registered plugin can receive events.
- The C ABI adapter is destroyed before its module handle, ensuring the plugin shutdown callback runs while module code is still loaded.
- Added compiler and Coder Checker `--plugin` options, including repeatable module paths.
- Added a real shared-module integration test that loads multiple modules, dispatches `AfterParse`, and verifies both a normal plugin diagnostic and containment of a deliberately thrown C ABI callback exception (`VPLUGABI005`).
- The C ABI adapter reports standard callback exceptions as `VPLUGABI005`, non-standard callback exceptions as `VPLUGABI006`, and nonzero callback return statuses as `VPLUGABI004`. Shutdown callbacks are required not to throw; the host swallows shutdown exceptions during noexcept teardown.
- Security boundary: dynamic loading is for trusted in-process modules only. Sandboxing and signature/provenance verification remain unimplemented.
