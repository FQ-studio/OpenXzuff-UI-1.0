# Gravity Brain native CUDA tensor initialization

gravity_tensor_init.cu is a native CUDA utility that creates one little-endian raw FP32 tensor file for the existing GNB v2 writer.

## Build and run on a CUDA-enabled notebook/runtime

```bash
cd /content/OpenXzuff-UI-1.0/ai/gravity/brain-0.5b/native-trainer
nvcc -O2 -std=c++17 gravity_tensor_init.cu -o gravity_tensor_init
nvidia-smi
./gravity_tensor_init smoke_tensor.f32 4096 20261204 0.02
test "$(stat -c %s smoke_tensor.f32)" -eq 16384
```

Expected final marker: GRAVITY_CUDA_TENSOR_INIT=PASS.

The output is a raw FP32 file named by the caller. The command takes output path, element count, deterministic seed, and optional normal-distribution standard deviation (default 0.02). The generated file can be consumed by gravity_gnb_v2_write.py only when its filename and byte length match the corresponding manifest tensor.

## Important scope

- The utility initializes one tensor per invocation using CUDA Philox normal samples.
- It validates finite values and writes through a temporary file before renaming.
- It reports the CUDA device actually selected by the runtime.
- It does not parse the manifest, choose architecture-specific initialization scales, run optimizer steps, or train the model.
- Do not feed arbitrary smoke-test weights into a release checkpoint or call them trained weights.
- Before initializing the complete 503,373,312-parameter model, the tensor-name-to-shape mapping and per-module initialization policy must be wired to the canonical manifest and reviewed. The full FP32 parameter payload alone is about 1.87 GiB, excluding optimizer state and temporary buffers.

This stage is an initialization primitive, not evidence of pretraining or model quality.
