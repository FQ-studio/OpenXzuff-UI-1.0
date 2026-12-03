# Gravity AI Checkpoint (.gac) Format Prototype

Version 1 binary container, little-endian:
- 8-byte magic: GRAVGAC plus NUL.
- Format version, training step, parameter count, dataset-manifest byte length.
- FP32 model weights.
- FP32 AdamW first and second moments.
- Dataset manifest bytes.
- 64-bit FNV-1a integrity checksum over preceding bytes.

Validation checks round-trip restoration, checksum corruption rejection and truncated-file rejection. The Actions workflow uploads a small synthetic smoke-test checkpoint artifact.

Security and production limitations:
- FNV-1a detects accidental corruption; it is not a cryptographic authenticity mechanism.
- No encryption, signatures, schema migration, tensor names/shapes, tokenizer state, scheduler state, RNG state, distributed rank state, or large-file streaming.
- Smoke test uses four parameters and synthetic metadata only. It is not a trained Gravity Brain checkpoint and does not contain Gravity Brain 300M/503M weights.
