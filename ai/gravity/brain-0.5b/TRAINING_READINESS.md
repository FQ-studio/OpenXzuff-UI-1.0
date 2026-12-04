# Gravity Brain training readiness

Current gate: architecture validation and first-source preprocessing.

- [x] 0.5B architecture dimensions selected.
- [x] Parameter count independently calculated by a dependency-free verifier.
- [x] FineWeb2 Malay shard pinned to an immutable upstream revision and SHA-256.
- [ ] Preprocessing workflow completed and audit manifest inspected.
- [ ] Gravity tokenizer implementation and version frozen.
- [ ] 8B-token corpus cleaned, deduplicated, tokenized, and audited.
- [ ] Train/validation/test manifests generated without leakage.
- [ ] Native training implementation and checkpoint format completed.
- [ ] GPU training environment provisioned and benchmarked.
- [ ] Training completed with resumable checkpoints and logs.
- [ ] Held-out multilingual and instruction evaluations passed.
- [ ] GNB export and C++ inference validated.
- [ ] INT8/INT4 Android performance measured.
- [ ] Android app integrated with the trained native model.
- [ ] APK built, installed, and tested on the target phone.

The preprocessing workflow handles one verified Malay FineWeb2 shard. It does not establish an 8B-token corpus. A downloaded source shard is not a tokenized corpus. An architecture config is not a model checkpoint. The Brain must not be marked trained until all training and evaluation evidence is published.
