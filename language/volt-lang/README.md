# Volt Lang

**Volt Lang is Xzuff Go under its new official name.** It is the same programming language and the same continuing compiler project—not a separate language, rewrite, or replacement compiler.

- Previous name: Xzuff Go
- Current name: Volt Lang
- Existing compiler, lexer, parser and RV64 backend: retained and extended.
- Existing source-language design: continued under the Volt Lang name.
- Existing Gravity Kernel `.xexe` output: retained unless a separately versioned format change is designed and tested.

## Language sections

1. **Volt Lang Basic** — the core language syntax and general-purpose programming facilities.
2. **Volt Lang AI** — the AI-oriented syntax defined by the language author.
3. **Volt Lang Hardware** — the hardware/RTL syntax defined by the language author, including the SystemVerilog `.sv` generation target.
4. **Volt Lang Game** — the additive game-development syntax for 2D, 2.5D and 3D, drafted in [GAME-SYNTAX-DRAFT-0.1.md](GAME-SYNTAX-DRAFT-0.1.md).

## Preservation rules

- Do not rewrite the user's existing Basic, AI or Hardware syntax when adding the Game section.
- Continue the existing Xzuff Go compiler/frontend and RV64 backend as Volt Lang's compiler/frontend and backend.
- Rename project-facing labels and commands carefully, keeping compatibility with existing Xzuff Go build paths until regression tests prove the Volt naming works.
- Treat any syntax not accepted by the compiler as a proposal, not as an implemented feature.

## Current implementation boundary

The existing compiler is a deliberately narrow native-code milestone. It currently accepts only:

```volt
function main() returns i32 {
    return 42;
}
```

It emits the existing Gravity Kernel RV64 `.xexe` format. The wider Basic syntax catalogue and the new Game syntax draft are not yet fully implemented by the compiler. The AI and Hardware sections must be integrated from their existing author-defined specifications without inventing replacement syntax.

## Development sequence

1. Preserve the existing Xzuff Go compiler and all working tests; treat them as the Volt Lang codebase.
2. Apply the Volt Lang name consistently to documentation, CLI and project metadata without breaking compatibility.
3. Inventory and preserve the existing Basic, AI and Hardware specifications.
4. Extend the shared lexer/parser and diagnostics.
5. Add Game syntax parsing and semantic checks.
6. Implement the game runtime in stages: 2D, 2.5D, then 3D.
7. Run the full existing CI suite plus Volt-specific conformance tests.
