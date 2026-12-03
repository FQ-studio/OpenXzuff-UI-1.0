# Gravity Memory Planner and Mixed Precision Prototype

C++20 CPU prototype providing:
- Bump-allocation memory arena with alignment, mark/rewind, capacity checks and peak accounting.
- BF16 conversion using round-to-nearest-even and NaN handling.
- BF16-rounded matrix inputs with FP32 accumulation.
- FP32 gradient accumulation.

Limitations:
- This is a basic arena allocator, not a full tensor lifetime planner.
- BF16 is emulated with software conversion on CPU; no hardware BF16 acceleration claim.
- No FP16, GPU kernels, activation checkpointing, optimizer-state offload or production model integration.
- No production GAC checkpoint serialization and no Gravity Brain 300M/503M training.
