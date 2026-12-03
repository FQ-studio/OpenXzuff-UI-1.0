# Gravity Batched Tensor Engine Prototype

C++20 CPU reference implementation for batch/sequence/hidden tensors.

Implemented and validated:
- Batch-aware matrix multiplication.
- Analytical backward kernels for matrix multiplication.
- RMSNorm forward and backward kernels with gamma gradients.
- Central finite-difference checks for selected input and weight gradients.

Scope:
- Early CPU reference kernel, not an optimized tensor library.
- Shape is represented as batch, sequence, hidden.
- No GPU, SIMD optimization, mixed precision, memory planner, attention backward, optimizer state serialization, or production GAC support yet.
- Does not train Gravity Brain 300M/503M.
