# Gravity Transformer Backward Prototype

Adds manual CPU backward kernels for grouped-query causal attention, RMSNorm, and SwiGLU. Uses finite-difference comparisons on selected input gradients as correctness checks.

This is an isolated kernel prototype, not yet integrated into TensorTape or a complete Transformer block. It does not train Gravity Brain or provide a production-grade tensor/autodiff framework.