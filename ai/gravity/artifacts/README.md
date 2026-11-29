# Gravity AI artifact manifests

This directory reserves the five planned Gravity Native Blob (GNB) artifacts:

- finetuning.gnb — reviewed multilingual data and fine-tuning configuration.
- skills.gnb — registry of callable Gravity AI skills.
- train.gnb — reproducible neural training job configuration.
- combination.gnb — composition manifest for model, tokenizer, RAG and skills.
- test.gnb — multilingual, behavioral, safety and regression evaluation plan.

## Current status

The five .gnb files are textual specification placeholders, not packed binary blobs, trained checkpoints, or executable RV64 images. Their implementation schemas and code are intentionally pending, as requested. Do not pass these manifests to the current GNB v1 native-code loader/converter.

The existing GNB v1 format in ../README-GNB.md is currently a native RV64 code-segment container. A typed Gravity Native Blob format for model weights, datasets, skills and training metadata must be specified before these manifests can be packed into real binary GNB artifacts.

No neural model is claimed to be trained or ready for open-ended chat by these placeholder files.
