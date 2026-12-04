# Gravity Brain Native CUDA Trainer — primitive foundation

This directory is the first native C++/CUDA training-backend foundation for Gravity Brain 0.5B.

## What this adds

- CUDA RMSNorm forward kernel.
- CUDA RMSNorm backward kernel (input gradient plus accumulated scale gradient).
- CUDA AdamW parameter-update kernel.
- A small executable self-test for the primitives.

## What this does not add yet

This is **not** a complete decoder-only Transformer trainer. It does not yet implement the complete 18-layer GQA/SwiGLU forward graph, all attention/MLP backward passes, gradient accumulation, distributed training, tokenizer/data pipeline, validation loop, .gac checkpoint/resume, or .gnb export. Do not label Gravity Brain 0.5B as trained based on these primitives.

## Build on a CUDA machine

Requirements: CUDA Toolkit with nvcc, a C++17-capable host compiler, and an NVIDIA GPU.

~~~bash
nvcc -O2 -std=c++17 -lineinfo gravity_cuda_primitives.cu -o gravity_cuda_primitives
./gravity_cuda_primitives
~~~

Expected final line: GRAVITY_CUDA_PRIMITIVES=PASS.

The self-test validates numerical behavior of the individual kernels only. It is not a model-quality or pretraining result.
