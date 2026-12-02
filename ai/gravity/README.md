# Gravity AI — Native Knowledge, GAIL and Inference

Gravity AI is an in-tree OpenXzuff UI subsystem implemented in C++20. It is not a separate Core edition.

## Implemented in this branch
- Existing custom embedded knowledge store, bounded .gxk binary persistence and BM25 lexical RAG.
- Existing INT8-weight native inference primitive.
- GAIL runtime entry points in C++: validates the initial @start/@ai/native/int8/code_end program envelope.
- Arithmetic Engine: integer addition, subtraction, multiplication, division (/ and ÷), unary signs, parentheses, precedence, division-by-zero rejection and signed 64-bit overflow checks.
- Sentence Engine: deterministic response templates for the 15 GLPS language identifiers. The caller can pass a detected response language; Unknown invokes GLPS detection and falls back to Malay if no language signal is present. These templates are not trained natural-language generation.
- Example source: examples/arithmetic.gxk. Host CMake tests exercise arithmetic, signed operands and multilingual sentence composition.
- No PyTorch, Python runtime or external database dependency.

## GAIL behavior and limits
The current GAIL runtime validates the program envelope and exposes arithmetic-expression evaluation. It does not yet parse arbitrary GAIL declarations or compile general GAIL programs to machine code. The arithmetic evaluator is deterministic C++; it is not neural inference. The `precision int8` setting applies to neural inference configuration and does not truncate exact integer arithmetic. Operation gating distinguishes binary arithmetic operators from unary signs.

## Honest model boundary
The inference primitive is not a trained language model. A trained/exported checkpoint, tokenizer and generation pipeline are still required for open-ended natural-language generation. Current RAG is lexical BM25, not embedding-based semantic retrieval. SentenceEngine uses deterministic per-language templates; it does not translate arbitrary content or generate free-form dialogue.

## Build and test
The top-level CMake build produces gravity-ai-test and gravity-gail-test. CTest covers SQL/RAG/inference primitives and GAIL arithmetic/sentence behavior. This implementation currently targets host C++20 for CI validation. RV64-native deployment still requires integration with the OS runtime, allocator, storage and scheduler.

## Native RV64 output

The GNB v1 container and ELF-to-GNB converter are specified in [README-GNB.md](README-GNB.md). Clang/LLVM is the code-generation backend: it produces a static RV64 ELF intermediate, and the separate `gravity-elf-to-gnb` host tool packages its loadable segments into the Gravity-specific `.gnb` format. This does not make Clang itself emit GNB. The GNB loader and end-to-end GAIL-to-C++ source generator remain integration work.

## GAIL command-line compiler/runtime

The `gravity-gail` host executable provides a usable first command-line
workflow for the currently implemented arithmetic GAIL subset:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target gravity-gail
build/gravity-gail check ai/gravity/examples/arithmetic.gxk
build/gravity-gail run ai/gravity/examples/arithmetic.gxk "6 * 7"
build/gravity-gail run ai/gravity/examples/arithmetic.gxk
```

The final command starts an interactive arithmetic REPL; enter `exit` to quit.
The loader checks balanced `@start` and `@ai` blocks, native/int8 settings,
the program terminator, declared quest/mechanism pairs and the sentence hook.
This is a runnable compiler/runtime front end for the supported arithmetic
subset, not yet a general GAIL-to-RV64 machine-code compiler.

Training, fine-tuning, dataset pipelines, learned tokenizer/model checkpoints,
and a general Neural Chat generator are not implemented by this CLI. The
existing `gravity-elf-to-gnb` tool is a separate native-code packaging step;
it does not compile GAIL source by itself.

## Gravity AI System Control API

The C++20 system-control API exposes the four agreed entry points:

- `gravity_observe()` — obtain a snapshot from a registered platform observer.
- `gravity_Assist()` — produce a proposed action from the latest valid observation.
- `gravity_execute()` — dispatch the pending action through a registered platform hook.
- `gravity_optimize()` — invoke a registered, bounded optimization hook.

Platform integrations register `ControlHooks` with
`gravity_configure_control()`. The API has no built-in Windows, GUI, game,
or kernel backend yet; an unconfigured hook returns an explicit error instead
of claiming work was done.

Execution is fail-closed: after `gravity_Assist()`, a trusted UI confirmation
handler must call `gravity_authorize_execution()`. The approval is one-shot
and the pending plan is consumed before the platform callback runs. The
platform hook must still enforce its own capability boundaries and must not
perform privileged, destructive, or anti-cheat-evasion actions without the
appropriate authorization. Optimization hooks should be bounded and reversible.

Build and test the API with the normal CMake/CTest flow. The regression test
covers missing backends, the observe/assist/execute/optimize path, approval
gating, one-shot execution, and reset behavior.
