# Gravity Full Transformer Training Smoke Test

This is the first end-to-end CPU training-path integration for the native Gravity Transformer prototypes.

The tiny reference model connects token embeddings, RMSNorm, RoPE, causal attention, residual path, SwiGLU, output projection, softmax cross-entropy, numerical central-difference gradients, and AdamW-style parameter updates. GitHub Actions trains on a small synthetic next-token dataset and requires loss to decrease.

## Important scope

- Functional integration smoke test, not a production training engine.
- Gradients use central finite differences for a tiny 46-parameter model; this is slow and unsuitable for 300M/500M pretraining.
- Tiny attention case; it does not validate production-scale multi-head kernels or full GQA tensor backward.
- Synthetic data, not the planned 8B-token licensed corpus.
- No 300M/503M Gravity Brain weights, production .gac checkpoint, tokenizer, GPU kernels, mixed precision, or Android inference package are produced.
- No PyTorch or Python training framework is used.
