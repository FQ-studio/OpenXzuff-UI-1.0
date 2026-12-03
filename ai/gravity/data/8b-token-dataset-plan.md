# Gravity AI — 8B-token dataset plan

**Status:** design target only. This document does not claim that an 8-billion-token corpus has been collected, licensed, cleaned, or used to train a model.

## Target

- Base model size: **0.5B parameters** (500 million parameters).
- Training corpus target: **8,000,000,000 deduplicated training tokens**.
- Token count means tokens produced by the eventual Gravity tokenizer, not bytes, words, files, or parameters.
- This is a 16:1 training-token-to-parameter ratio. It is a starting target, not a guarantee of model quality.
- Evaluation and test data must be held out and are not counted toward the 8B training-token target.

## Proposed training mix

These are planning allocations, not existing data or claims about availability.

| Corpus family | Share | Target tokens |
|---|---:|---:|
| English general knowledge and high-quality prose | 25% | 2.0B |
| Malay and Indonesian | 25% | 2.0B |
| Other languages (balanced by language/script) | 15% | 1.2B |
| STEM, computing, engineering and technical material | 15% | 1.2B |
| Instruction, dialogue and task-following examples | 10% | 0.8B |
| Programming/code and documentation | 10% | 0.8B |
| **Total** | **100%** | **8.0B** |

The multilingual allocation must be measured per language and script. Do not claim equal fluency merely because a language appears in the corpus. Increase or rebalance a language only when licensed, high-quality data and evaluation coverage exist.

## Data acquisition rules

1. Use public-domain, permissively licensed, or explicitly authorized datasets only.
2. Record source name, source URL, version/date, license, language, domain, and acquisition method for every shard.
3. Follow source terms, attribution requirements, privacy rules, and applicable law. Do not scrape private accounts, personal messages, paywalled material, or content whose license is unclear.
4. Do not use Gravity AI's own unverified generated answers as ground-truth training data. Synthetic examples may be included only when clearly tagged, reviewed, and tested for contamination.
5. Exclude or carefully filter personal data, credentials, malware instructions, spam, duplicates, corrupted text, and low-quality machine-generated content.

## Required data pipeline

1. **Ingest:** immutable raw shard plus provenance metadata.
2. **Normalize:** decode text safely, normalize Unicode, preserve code and language-specific writing systems.
3. **Detect:** language/script identification with confidence scores; keep uncertain records quarantined.
4. **Filter:** quality, safety, privacy, license and format checks.
5. **Deduplicate:** exact and near-duplicate detection across all sources and splits.
6. **Tokenize:** use a versioned Gravity tokenizer; count tokens after final normalization.
7. **Pack:** create deterministic training sequences with documented sequence length and packing policy.
8. **Split:** source-aware train/validation/test split before training; prevent near-duplicates crossing splits.
9. **Audit:** publish per-language/domain token counts, rejection counts, license inventory, and reproducible manifests.

## Suggested repository layout

```text
ai/gravity/data/
  README.md
  sources/
    manifest.schema.json
    sources.example.jsonl
  manifests/
    train.example.json
    validation.example.json
    test.example.json
  scripts/
    ingest.py
    normalize.py
    detect_language.py
    filter_quality.py
    deduplicate.py
    count_tokens.py
    pack_sequences.py
    audit_corpus.py
  reports/
    .gitkeep
```

The example manifests must contain metadata and placeholder entries only. Do not commit a huge corpus, private data, API keys, or copyrighted source dumps into Git.

## Training and evaluation gates

- First validate the tokenizer on representative Malay, Indonesian, English, and other target scripts.
- Establish a small end-to-end pilot before scaling to billions of tokens.
- Train on remote compute with a documented hardware/software configuration. A normal GitHub-hosted Actions runner must not be assumed to provide a GPU.
- Save checkpoints with model config, tokenizer version, dataset-manifest hash, optimizer state, training step, and license/provenance report.
- Evaluate held-out language modeling, instruction following, arithmetic correctness, factual retrieval, safety, latency, and regression tests.
- Do not describe the 0.5B model as trained or capable until checkpoints and reproducible evaluation results exist.

## Completion criteria

The 8B target is reached only when the final audited manifest reports at least 8,000,000,000 deduplicated training tokens under the exact Gravity tokenizer version, all source licenses/provenance are recorded, and validation/test splits remain held out. A folder of files or a generated token-count estimate is not sufficient evidence.
