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

## Inference kernel pilot

`gravity_inference_kernels.cu` adds standalone CUDA inference-side primitives:

- Adjacent-pair RoPE for one decode token across heads.
- KV-cache append using head-major `[kv_heads, max_seq, head_dim]` layout.
- Deterministic greedy argmax sampling (lowest token ID wins ties).

Build and run on a CUDA machine:

~~~bash
nvcc -O2 -std=c++17 -lineinfo gravity_inference_kernels.cu -o gravity_inference_kernels
./gravity_inference_kernels
~~~

Expected markers:

- `ROPE_TOKEN_FORWARD=PASS`
- `KV_CACHE_APPEND=PASS`
- `GREEDY_ARGMAX=PASS`
- `GRAVITY_INFERENCE_KERNELS=PASS`

These are isolated kernel self-tests, not a complete inference runtime. The production decode path still needs token embedding, Q/K/V and output projections, attention integration with the KV cache, all 18 decoder blocks, final normalization and LM head, tokenizer, sampling controls, batching, memory management, and checkpoint loading. The existing GQA/SwiGLU and RMSNorm forward kernels are separate prototypes and are not yet wired into a single end-to-end decode graph. No trained 0.5B weights are included.

## One-block inference integration smoke test

`gravity_inference_block_smoke.cu` is a self-contained, deliberately tiny CUDA integration test. It wires together RMSNorm, Q/K/V projections, RoPE, KV-cache append, one-token GQA decode, attention output projection and residual, second RMSNorm, gate/up projections, SwiGLU, down projection and residual, a toy LM head, and greedy argmax.

Build and run:

~~~bash
nvcc -O2 -std=c++17 -lineinfo gravity_inference_block_smoke.cu -o gravity_inference_block_smoke
./gravity_inference_block_smoke
~~~

Expected markers:

- `INFERENCE_BLOCK_FINITE=PASS`
- `INFERENCE_GREEDY_TOKEN=<integer>`
- `GRAVITY_ONE_BLOCK_INFERENCE_SMOKE=PASS`

This validates only a synthetic one-token, one-block path with tiny dimensions and generated weights. It is not the production 18-layer 0.5B inference engine, does not load trained weights or a tokenizer, and does not establish model quality or generation performance. The test uses simple reference kernels, not optimized production GEMM/attention kernels.

## 18-layer autoregressive decode smoke test

`gravity_18layer_decode_smoke.cu` exercises a sequential 18-block decoder path for two decode steps with a deliberately tiny test shape (hidden=16, 4 query heads, 2 KV heads, head_dim=4, FFN=32, vocab=64). Each layer has its own synthetic weights and KV cache. The generated token from the first step is fed back as the next step's input. The LM head reuses the synthetic embedding matrix (tied embeddings).

Build and run:

~~~bash
nvcc -O2 -std=c++17 -lineinfo gravity_18layer_decode_smoke.cu -o gravity_18layer_decode_smoke
./gravity_18layer_decode_smoke
~~~

Expected markers:

- `DECODE_STEP_0_TOKEN=<integer>`
- `DECODE_STEP_1_TOKEN=<integer>`
- `LAYERS_EXECUTED=18`
- `DECODE_STEPS=2`
- `GRAVITY_18LAYER_DECODE_SMOKE=PASS`

This is an 18-layer control-flow/integration smoke test, **not** the configured 0.5B model: its dimensions and weights are synthetic and much smaller than `model_config.json`. It has no production tokenizer, trained checkpoint, .gnb loader, optimized matrix multiplication/attention, batching, or model-quality validation. It must pass on a real CUDA run before being marked tested.
