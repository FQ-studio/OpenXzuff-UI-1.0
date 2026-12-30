# Volt Lang compiler — initial Gravity Kernel native-code milestone

This is a real but deliberately limited C++20 compiler implementation. It is not a complete Volt Lang compiler yet.

## Supported source subset

The compiler and shared `volt-check` lexer/parser also accept a leading Volt Address Alias (VAA) declaration:

```volt
@address_alias {
    KERNEL_RAM = 0x80001000;
    SYSTEM_MEMORY = KERNEL_RAM;
    `Gemini Error` = 0xA0000000;
}
@main
```

VAA currently performs compile-time alias resolution and validation. It supports unsigned 64-bit hexadecimal addresses, forward alias references, multiple distinct names for one address, and backtick-quoted names containing spaces. Duplicate names, unknown references, circular references, malformed hex values and values outside the RV64 unsigned range are rejected. This milestone registers and validates aliases; it does not yet generate memory-load/store instructions or prove that an address is mapped or safe to access at runtime.


```volt
@main
```

The shortest supported entry point is `@main`. It implicitly has return type `i32` and default exit value `0`. An explicit exit value is also supported:

```volt
@main {
    return 42;
}
```

Only one `@main` entry point is supported. An explicit return literal must fit signed 32-bit range (-2147483648 through 2147483647). An empty `@main {}` block also defaults to 0. The compiler splits larger immediates into RV64 `lui` and `addiw` instructions; `addiw` sign-extends the final 32-bit result. The lexer handles identifiers, decimal integer literals, punctuation, whitespace and `//` comments. Unsupported statements and trailing tokens are rejected.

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
./build/volt-compiler language/xzuff-go/tests/return_42.xl build/return_42.exl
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
./build/volt-check language/xzuff-go/tests/return_42.xl
./build/volt-check --json language/xzuff-go/tests/return_42.xl
```

The checker returns exit code 0 for accepted source, 1 for source or file-read errors, and 2 for command-line usage errors. JSON mode emits an `ok` flag and structured diagnostics.

For Basic modules without an `@address_alias` block, Coder Checker now uses the shared `BasicParser` and `BasicSemanticAnalyzer`. It checks module/import declarations, typed constants and variables, function signatures and calls, return types, lexical scopes, immutable assignment rules, arithmetic/logical operand types, and boolean conditions for `if` and `while`. Imported member calls are accepted with a warning because the external module resolver and imported function signature database are not yet implemented.

The existing address-alias source form continues through its dedicated parser path. The expanded Basic parser is not yet the complete Volt Lang grammar, and successful checking does not mean the current RV64 backend can emit code for every accepted construct.

## User-facing `volt` CLI

The terminal-facing command dispatcher is built as `volt`. Build all targets with CMake, then keep `volt`, `volt-check`, and `volt-compiler` in the same output directory.

```sh
./build/volt create HelloWorld
cd HelloWorld
../build/volt check
../build/volt run
../build/volt build
```

- `volt create <name>` creates `volt.project`, `src/main.xl`, and `tests/smoke_test.xl`.
- `volt check` runs Coder Checker against `src/main.xl`.
- `volt run` is the project test command. It checks each `.xl` file under `tests/`; it does **not** invoke the compiler or create a build artifact. At this milestone, these are source smoke tests because test assertions and runtime execution are not implemented yet.
- `volt build` runs Coder Checker first, then invokes the compiler to write `build/<project-name>.exl`.
- `volt delete <name>` only targets a project directly under the current directory and requires typing `DELETE` before recursive removal.

The current `volt` CLI is an initial command dispatcher, not a complete package manager or runtime. It relies on the sibling `volt-check` and `volt-compiler` executables.
