# Gravity Tensor Autodiff Prototype

Initial dependency-free C++20 tensor/autodiff milestone:

- Row-major 2D tensor storage.
- Matrix multiplication and row-bias broadcast addition.
- tanh and sigmoid activations.
- Mean-squared-error scalar reduction.
- Reverse-mode gradients for the operations above.
- Finite-difference gradient check for a matrix-multiplication input.

This is a CPU reference prototype, not a production tensor backend. It does not yet include batched/GPU kernels, mixed precision, Transformer blocks, large-model memory management, or production checkpoint integration.