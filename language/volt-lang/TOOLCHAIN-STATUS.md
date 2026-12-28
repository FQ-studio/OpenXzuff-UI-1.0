# Volt Compiler and VCook — Toolchain Status

**Release track:** 0.1.0-dev  
**Status:** VCook foundation implemented; Volt Compiler remains an early RV64 code-generation milestone.

## Tool roles

| Tool | Responsibility |
|---|---|
| Volt Compiler | Volt source frontend, semantic analysis, intermediate representation, target code generation and executable emission |
| VCook | Volt project creation, configuration, build orchestration, tests and clean |
| Volt Checker | Source validation and diagnostics |
| Volt Game Checker | Initial structural validation for Volt Lang Game declarations |

VCook is the project/build orchestrator. It is not itself the language compiler. This is the same separation of responsibilities used by build systems and compilers in established toolchains.

## VCook 0.1.0-dev commands

```sh
vcook init MyProject
cd MyProject
vcook configure
vcook build
vcook test
vcook clean
```

The project manifest is `volt.project`:

```ini
name = "MyProject"
source = "src/main.xl"
tests = "tests"
```

The current build target is `rv64-gravity`, emitting the existing Gravity Kernel `.exl` executable format. VCook validates the source before invoking Volt Compiler. Source paths must be relative to the project and use `.xl`; `.xgo` is not supported.

## Implemented in this milestone

- Native VCook executable built by the repository CMake build.
- `init`, `configure`, `build`, `test`, `clean`, `doctor`, `--help` and `--version`.
- Manifest validation, duplicate-key detection, source-extension validation and project-relative source checks.
- Compiler/checker discovery beside the VCook executable.
- Validation-before-code-generation build flow.
- End-to-end CTest smoke test for project creation, configuration, compilation, tests and cleanup.

## Compiler implementation boundary

The current Volt Compiler is not yet feature-equivalent to Clang or GCC. Its native-code milestone currently accepts the documented `@main` subset (including a constant i32 exit value), validates `@address_alias`, and emits a small RV64 Gravity Kernel `.exl` executable. The broader Volt Basic, AI, Hardware and Game language specifications are not all implemented by the compiler.

Do not advertise unimplemented syntax, optimization levels, debug information, linker behavior, standard-library coverage, AI training, hardware RTL generation or game code generation as working features.

## Roadmap to a production-grade toolchain

1. **Frontend:** unified lexer, parser, AST, name resolution, type checking, modules and actionable diagnostics for the author-defined Volt syntax.
2. **Intermediate representation:** typed, target-independent IR with verification and stable serialization.
3. **Backend:** RV64 instruction selection, register allocation, calling convention, relocations, object files and executable linking.
4. **Optimization:** verified optimization passes, optimization levels and reproducible builds.
5. **Developer tools:** formatter, linter, debugger metadata, dependency graph, package management and language-server protocol.
6. **Volt AI:** implement the accepted AI syntax and model/data pipeline without changing its authored grammar.
7. **Volt Hardware:** parse the preserved Hardware syntax and emit synthesizable SystemVerilog `.sv` only when hardware semantics are specified.
8. **Volt Game:** integrate the Game AST and semantic analysis, then implement 2D, 2.5D and 3D runtime/build backends.
9. **Cross-target toolchain:** explicit target triples, sysroots, ABI definitions, host/target separation and cross-compilation tests.
10. **Conformance:** language test suite, negative tests, backend tests, reproducible artifacts and real hardware validation.

"Comparable toolchain quality" is a long-term engineering target measured by conformance, supported language features, generated-code correctness, diagnostics, performance and platform coverage—not by executable names or command count.
