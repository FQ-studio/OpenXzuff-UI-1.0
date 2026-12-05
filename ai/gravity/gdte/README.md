# Gravity Distributed Training Engine (GDTE) — Native prototype

The checkpoint extension is **.gac** (Gravity AI Checkpoint). This prototype
uses native C++20 and has no PyTorch dependency.

## What the workflow tests
Four independent GitHub Actions runner jobs each compile the C++ worker,
compute gradients for a deterministic shard of a tiny linear-regression
demonstration, and upload a gradient packet. A separate aggregation job
downloads all four packets, calculates a sample-weighted mean gradient,
performs one optimizer update, and writes a GAC artifact.

## Important limitation
**This is a distributed-protocol smoke test, NOT Gravity Brain training.**
The demo is a two-scalar linear model, not the 300M/503M decoder. It does not
implement production tensor/autograd kernels, the real model, or a full-model
resumable checkpoint. GitHub Actions jobs exchange artifacts at job boundaries;
they do not maintain live peer-to-peer gradient communication. Do not claim
the Brain is trained if this workflow passes.

## GAC v1 prototype
The smoke checkpoint records format version, engine, model kind (explicitly
marked as a protocol smoke test), step, toy weight and bias, and an FNV-1a
checksum. Production GAC still needs tensor metadata, optimizer/scheduler/RNG
state, model and dataset hashes, tokenizer identity, sampler position, robust
binary serialization, integrity validation, and atomic recovery.

## Next milestones
1. Native C++ tensor and autograd kernels.
2. Implement and test the 300M architecture and tokenizer.
3. Finalize versioned GAC serialization.
4. Implement real model data-parallel gradient synchronization.
5. Benchmark and provision compute suitable for actual pretraining.