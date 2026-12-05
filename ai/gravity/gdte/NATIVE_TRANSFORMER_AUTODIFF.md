# Native Transformer Reverse-Mode Training

This prototype replaces finite-difference gradients with a native scalar reverse-mode autodiff tape. The graph covers embedding lookup, RMSNorm, RoPE, causal two-token attention, residual connection, SwiGLU, output projection, softmax and cross-entropy. Gradients accumulate across a tiny synthetic next-token batch and AdamW updates the parameters.

## Scope
- C++20 only; no PyTorch or Python ML framework.
- Tiny 46-parameter reference model and synthetic data.
- CPU scalar graph is a correctness prototype, not an optimized tensor engine.
- Tiny single-query-head attention, not production multi-head/GQA scale.
- Does not train Gravity Brain 300M/503M or consume the planned 8B-token corpus.
- Does not serialize a production GAC checkpoint or provide GPU/mixed-precision kernels.
