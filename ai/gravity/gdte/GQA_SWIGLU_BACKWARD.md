# Gravity GQA and SwiGLU Backward Prototype

C++20 CPU reference kernels for grouped-query causal attention and SwiGLU.

- GQA supports query-head count divisible by KV-head count.
- Attention uses causal softmax and shared KV heads across query-head groups.
- Backward computes gradients for Q, K and V.
- SwiGLU backward computes gate and up-projection gradients.
- Selected gradients are checked against central finite differences.

This is a small correctness prototype, not an optimized production kernel. It is not yet integrated into the complete Transformer autodiff/tensor graph and does not train the 300M/503M Gravity Brain.
