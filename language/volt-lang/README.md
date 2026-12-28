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

1. **Volt Lang Basic** — the core language syntax and general-purpose programming facilities.
2. **Volt Lang AI** — the AI-oriented syntax defined by the language author.
3. **Volt Lang Hardware** — the hardware/RTL syntax defined by the language author, including the SystemVerilog `.sv` generation target.
4. **Volt Lang Game** — the additive game-development syntax for 2D, 2.5D and 3D, drafted in [GAME-SYNTAX-DRAFT-0.1.md](GAME-SYNTAX-DRAFT-0.1.md).

The preserved Hardware declarations are recorded in [HARDWARE-SYNTAX-REFERENCE.md](HARDWARE-SYNTAX-REFERENCE.md). The RTL output contract is SystemVerilog `.sv` only. The AI syntax must be integrated from the author's accepted specification; no replacement syntax is to be invented.

## Preservation rules

- Do not rewrite the user's existing Basic, AI or Hardware syntax when adding the Game section.
- Continue the existing Xzuff Go compiler/frontend and RV64 backend as Volt Lang's compiler/frontend and backend.
- Rename project-facing labels and commands carefully, Volt Lang is the sole current language identity; do not retain `.xgo` source compatibility or old Xzuff Go CLI aliases.
- Treat any syntax not accepted by the compiler as a proposal, not as an implemented feature.

## Current implementation boundary

The existing compiler is a deliberately narrow native-code milestone. It currently accepts only:

```volt
function main() returns i32 {
    return 42;
}
```

It emits Gravity Kernel RV64 executable payloads; Volt projects use the `.exl` filename extension with the existing Gravity Kernel executable payload/ABI. The wider Basic syntax catalogue and the new Game syntax draft are not yet fully implemented by the compiler. The AI and Hardware sections must be integrated from their existing author-defined specifications without inventing replacement syntax.

## Development sequence

1. Preserve the existing Xzuff Go compiler and all working tests; treat them as the Volt Lang codebase.
2. Apply the Volt Lang name consistently to documentation, CLI and project metadata without breaking compatibility.
3. Inventory and preserve the existing Basic, AI and Hardware specifications.
4. Extend the shared lexer/parser and diagnostics.
5. Add Hardware parsing and SystemVerilog `.sv` generation using the preserved author syntax; integrate the accepted AI syntax without redesign.
6. Add Game syntax parsing and semantic checks.
7. Implement the game runtime in stages: 2D, 2.5D, then 3D.
8. Run the full existing CI suite plus Volt-specific conformance tests.
