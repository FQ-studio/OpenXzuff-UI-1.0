# Native Gravity Autodiff GDTE

This milestone adds a dependency-free C++20 reverse-mode scalar autodiff tape, a 2-2-1 MLP training example, four artifact-separated worker jobs, gradient aggregation, and a native AdamW update. The checkpoint records parameters and first/second optimizer moments.

## Scope and limitations

- The model is a tiny nine-parameter MLP used to validate the training engine.
- It is not the 300M/0.5B Gravity Brain and does not train on the planned corpus.
- The current tape is scalar reverse-mode autodiff, not yet a production tensor library. It does not yet implement batched tensor kernels, Transformer/GQA, RoPE, RMSNorm, SwiGLU blocks, mixed precision, or GPU kernels.
- GitHub Actions artifacts provide between-job gradient handoff, not live synchronous all-reduce.
- The GAC emitted here is a prototype checkpoint, not a stable production format. It includes parameter values and AdamW moments for this tiny model.

Next engineering gates: tensor storage and kernels; gradient-check tests; Transformer forward/backward; scalable checkpoint serialization; tokenizer and audited corpus; then actual Brain training on suitable GPU compute.
