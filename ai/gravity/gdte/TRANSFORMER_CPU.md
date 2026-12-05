# Gravity Transformer CPU Kernel Prototype

Implements a small CPU reference path for RMSNorm, RoPE, grouped-query causal self-attention, and SwiGLU in dependency-free C++20.

Validation covers finite outputs, head-group divisibility, tensor shapes, and future-token invariance for causal attention.

Limitations: reference implementation only; no tensor/autodiff integration, backward pass, batching across examples, optimized kernels, GPU, mixed precision, KV cache, or large-model performance claims.