# Gravity Native Neural Distributed Smoke Test

This is a small neural-network protocol test implemented in native C++20.

- Model: 2-input / 2-hidden-unit tanh / 1-output sigmoid MLP (9 parameters).
- Dataset: four XOR samples, split one sample per independent Actions worker.
- Each worker performs forward propagation, binary-cross-entropy loss and backpropagation.
- The coordinator averages all four gradient packets, applies one SGD step and asserts full-dataset loss decreases.
- A `.gac` smoke checkpoint records parameters, step, worker/sample counts, before/after loss and FNV-1a checksum.

This validates neural forward/backprop and artifact-mediated gradient aggregation, not just linear regression.

**Not a Gravity Brain training run:** this MLP has nine parameters. It is not the planned 300M model, does not train on the planned corpus, and does not establish language ability or production checkpoint compatibility. Actions artifacts synchronize only between jobs; this is not live all-reduce.