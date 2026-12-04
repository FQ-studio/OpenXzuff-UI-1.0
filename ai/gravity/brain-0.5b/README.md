# Gravity Brain 0.5B

This directory defines the first auditable 0.5B decoder-only language-model architecture for Gravity AI.

## Architecture

- 18 decoder blocks
- Hidden width: 1,536
- 24 query heads / 8 key-value heads (GQA)
- Head dimension: 64
- SwiGLU intermediate width: 4,096
- Vocabulary target: 32,768 tokens
- RMSNorm + RoPE, no linear biases
- Tied input embedding and output projection
- Context target: 2,048 tokens

The parameter auditor calculates **503,373,312 parameters**, including token embeddings and normalization weights. This is approximately 0.503B, within the 0.5B model-size target.

## Important status distinction

This commit adds a model architecture specification and an automated parameter-count check. It does **not** contain trained weights, a tokenizer model, an optimizer checkpoint, or a completed training run. It must not be presented as a trained Brain yet.

## Data

The project has an 8B-token corpus target. The existing dataset pipeline downloaded one FineWeb2 Malay shard as a GitHub Actions artifact (about 4.85 GB). That is a raw source shard, not 8B tokens and not a training-ready corpus. It still needs license/provenance review, cleaning, deduplication, tokenization, token counting, and held-out splits.

## Training and deployment gates

1. Freeze and test the Gravity tokenizer and multilingual coverage.
2. Prepare a legally reviewed, deduplicated 8B-token corpus with immutable manifests.
3. Integrate the existing C++ GAIL/knowledge/inference groundwork from the separate, still-open PR #19 (`feat/gail-compiler-cli`), then implement and test the native neural training/inference path and checkpoint format.
4. Train on suitable GPU compute; ordinary GitHub-hosted CPU runners are not a suitable 0.5B pretraining environment.
5. Publish checkpoint metadata, training logs, dataset-manifest hash, and held-out evaluation results.
6. Convert/export to GNB and validate native C++ inference before Android integration.
7. Quantize to INT8/INT4 and measure RAM, latency, and answer quality on target Android hardware.

The C++ GAIL implementation is currently in a separate unmerged PR (#19); this branch does not yet contain or link that runtime. Its deterministic arithmetic and language templates are not a trained neural model. No model quality, multilingual fluency, game-playing ability, or Android inference capability is claimed by this architecture specification.
