# Gravity Transformer CUDA kernel pilot

This pilot adds correctness-oriented CUDA kernels for two model operations:
- Grouped Query Attention (GQA) causal attention forward, with query-head to KV-head mapping.
- SwiGLU elementwise activation.

This is a small-shape correctness test, not a fused/optimized production kernel and not a complete Transformer. It does not implement projection matrices, RoPE, RMSNorm integration, residual paths, any backward kernels for attention/SwiGLU, optimizer integration, tokenizer, corpus loader, checkpointing, or 18-layer training.

## Build and run

~~~bash
nvcc -O2 -std=c++17 gravity_transformer_kernels.cu -o gravity_transformer_kernels
./gravity_transformer_kernels
~~~

Expected final line: GRAVITY_TRANSFORMER_KERNELS=PASS.

The test compares CUDA outputs against CPU reference calculations on deterministic toy tensors. Passing establishes only these two kernel operations on the tested GPU.
