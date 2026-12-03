# Gravity Brain training readiness

Current gate: architecture validation only.

- [x] 0.5B architecture dimensions selected.
- [x] Parameter count independently calculated by a dependency-free verifier.
- [ ] Gravity tokenizer implementation and version frozen.
- [ ] 8B-token corpus cleaned, deduplicated, tokenized, and audited.
- [ ] Train/validation/test manifests generated without leakage.
- [ ] Native training implementation and checkpoint format completed.
- [ ] GPU training environment provisioned and benchmarked.
- [ ] Training completed with resumable checkpoints and logs.
- [ ] Held-out multilingual and instruction evaluations passed.
- [ ] GNB export and C++ inference validated.
- [ ] INT8/INT4 Android performance measured.

A downloaded source shard is not a tokenized corpus. An architecture config is not a model checkpoint. The Brain must not be marked trained until all training and evaluation evidence is published.
