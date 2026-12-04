# Gravity Compute Abstraction (GCA)

GCA is the backend boundary inside Gravity Brain 0.5B. Training code calls one
C++20 interface; backend implementations provide the tensor operations.

## Current implementation

- gravity_compute.hpp: backend-neutral tensor views, status contract and ComputeEngine API.
- gravity_compute_cpu.cpp: executable CPU reference for MatMul, RMSNorm, SwiGLU and AdamW.
- test_gravity_compute.cpp: deterministic CPU contract tests.

The CPU implementation is the reference for correctness and runs without a
CUDA GPU or TPU quota.

## Backend contract

Every backend implements the same gravity::compute::Backend methods:
MatMul, RMSNorm, SwiGLU, AdamW and synchronize.

The CUDA adapter will implement this contract with native CUDA kernels and
NVCC. The XLA/PJRT adapter will lower supported operations to XLA and execute
them through PJRT. These are separate implementations: CUDA kernels cannot
run on a TPU, and PJRT does not compile .cu files.

## Shared weights

GCA operates on tensor views and does not prescribe a compiler-specific
weight format. Gravity Tensor Storage owns serialization. CUDA and XLA/PJRT
must agree on tensor name, shape, dtype, layout and byte order before sharing
a .weight representation. The .gnb checkpoint container remains a separate
packaging layer.

## Build and test the reference backend

Run from this directory:

    g++ -std=c++20 -O2 -Wall -Wextra -Werror gravity_compute_cpu.cpp test_gravity_compute.cpp -o test_gravity_compute
    ./test_gravity_compute

Expected markers:
- GCA_CPU_MATMUL=PASS
- GCA_CPU_RMSNORM=PASS
- GCA_CPU_SWIGLU=PASS
- GCA_CPU_ADAMW=PASS
- GCA_SHAPE_GUARD=PASS
- GRAVITY_COMPUTE_ABSTRACTION=PASS

## Scope

This adds the shared API and CPU reference backend only. CUDA and XLA/PJRT
adapters, distributed execution, a complete Transformer training graph, and
trained model weights are not claimed as implemented by this change.
