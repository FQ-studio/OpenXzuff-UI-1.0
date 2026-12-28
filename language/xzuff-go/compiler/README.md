# Volt Lang compiler — initial Gravity Kernel native-code milestone

This is a real but deliberately limited C++20 compiler implementation. It is not a complete Volt Lang compiler yet.

## Supported source subset

```volt
function main() returns i32 {
    return 42;
}
```

Only one `main` function returning a signed integer literal is supported. The literal must fit signed 32-bit range (-2147483648 through 2147483647). The compiler splits larger immediates into RV64 `lui` and `addiw` instructions; `addiw` sign-extends the final 32-bit result. The lexer handles identifiers, decimal integer literals, punctuation, whitespace and `//` comments. Unsupported statements and trailing tokens are rejected.

## Output: OpenXzuff `.exl`

The compiler emits a 32-byte `.exl` v1 header followed by RV64 machine code. It does **not** target Linux or emit ELF. Header details and syscall rules are documented in [`Kernel/ABI/GRAVITY-RV64-USER-ABI-v1.md`](../../../Kernel/ABI/GRAVITY-RV64-USER-ABI-v1.md).

The generated entry stub does three things:

1. `addi` sets small exit values directly; `lui` plus `addiw` builds larger signed 32-bit exit values in `a0`; the word operation preserves the signed i32 result at the positive boundary.
2. `addi a7, zero, 0` selects Gravity Kernel `Exit` (syscall ID 0).
3. `ecall` requests the kernel service.

The syscall ID matches `SyscallId::Exit` in `Kernel/include/openxzuff/kernel/contracts.hpp`. The kernel now has a host-testable `.exl` image validator that checks magic, format version, header size, architecture, ABI version, reserved flags, code length and entry bounds. This validator does not map memory or start a process. The actual user-mode loader, trap handler and syscall dispatcher still need implementation and integration tests. A `.exl` file therefore must not yet be described as runnable on the current kernel scaffold.

## Build and test

With CMake 3.20+ and a C++20 compiler:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/volt-compiler language/volt-compiler/tests/return_42.xl build/return_42.exl
```

The built-in self-test compares RV64 instruction encodings for return values 0, 42, 65536, INT32_MIN and INT32_MAX. CI checks that output is larger than the 32-byte header and begins with the `.exl` magic. These tests validate the compiler's current narrow subset, not a physical boot or execution on Gravity Kernel.

## Not implemented yet

- General expressions, variables, function calls, multiple functions and modules.
- Full grammar, AST, semantic/type checking and complete diagnostics.
- Branches, loops, strings, records, generics, ownership and GUI syntax.
- Relocations, symbol tables, linker and process-start integration.
- Actual Gravity Kernel trap entry, syscall dispatch and process setup.
- Standard library, memory model, stack/heap setup and broad conformance tests.

Do not advertise this compiler as 100% complete until the language spec, code generation, `.exl` loader, ABI implementation and tests are complete.


## Coder Checker

A separate `volt-check` executable is built from the same lexer and parser source as the compiler, so syntax validation uses the same grammar instead of a separately maintained parser.

```sh
./build/volt-check language/volt-compiler/tests/return_42.volt
./build/volt-check --json language/volt-compiler/tests/return_42.volt
```

The checker returns exit code 0 for accepted source, 1 for source or file-read errors, and 2 for command-line usage errors. JSON mode emits an `ok` flag and diagnostic message(s). The supported grammar is still only the current `main() returns i32 { return INTEGER; }` subset; it is not yet a full Volt Lang linter or type checker.

## User-facing `volt` CLI

The terminal-facing command dispatcher is built as `volt`. Build all targets with CMake, then keep `volt`, `volt-check`, and `volt-compiler` in the same output directory.

```sh
./build/volt create HelloWorld
cd HelloWorld
../build/volt check
../build/volt run
../build/volt build
```

- `volt create <name>` creates `volt.project`, `src/main.volt`, and `tests/smoke_test.volt`.
- `volt check` runs Coder Checker against `src/main.volt`.
- `volt run` is the project test command. It checks each `.volt` file under `tests/`; it does **not** invoke the compiler or create a build artifact. At this milestone, these are source smoke tests because test assertions and runtime execution are not implemented yet.
- `volt build` runs Coder Checker first, then invokes the compiler to write `build/<project-name>.exl`.
- `volt delete <name>` only targets a project directly under the current directory and requires typing `DELETE` before recursive removal.

The current `volt` CLI is an initial command dispatcher, not a complete package manager or runtime. It relies on the sibling `volt-check` and `volt-compiler` executables.
