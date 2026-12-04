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


## CUDA/NVCC backend

`gravity_compute_cuda.cu` implements the same backend contract with native
CUDA kernels for MatMul, RMSNorm, SwiGLU and AdamW. The current GCA tensor
views are host-resident, so this first adapter stages buffers to and from the
GPU for each operation. It is a correctness/integration backend, not yet a
high-throughput training path with persistent device-resident tensors.

Compile and run on a CUDA machine with a visible NVIDIA GPU:

    nvcc -std=c++20 -O2 gravity_compute_cuda.cu test_gravity_compute_cuda.cu -o test_gravity_compute_cuda
    ./test_gravity_compute_cuda

Expected runtime markers include:
- GCA_CUDA_MATMUL=PASS
- GCA_CUDA_RMSNORM=PASS
- GCA_CUDA_SWIGLU=PASS
- GCA_CUDA_ADAMW=PASS
- GRAVITY_CUDA_BACKEND=PASS

GitHub Actions currently verifies NVCC compilation in an NVIDIA CUDA
development container and runs the CPU contract tests. That hosted job does
not expose a physical GPU, so the CUDA runtime test must be run on Colab/T4
or another CUDA-equipped machine.

## XLA/PJRT status

The XLA/PJRT backend is not implemented yet. PJRT is a runtime API, not a
compiler for CUDA `.cu` sources: Gravity must lower the GCA operations to an
XLA program (for example StableHLO/MLIR), compile that program for the selected
PJRT platform, and execute it through the PJRT client. The TPU adapter must
then pass the same numerical contract tests as CPU and CUDA. Do not select
`BackendKind::xla_pjrt` as an available backend until that adapter and its
TPU runtime tests exist.
