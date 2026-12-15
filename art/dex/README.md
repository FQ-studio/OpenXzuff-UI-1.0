# DEX subsystem

Planned components:

1. DEX 035/037/038/039/040/041 header and section parser (select versions explicitly).
2. Bounds-checked string, type, prototype, field, method and class table readers.
3. Bytecode instruction decoder with payload and branch-target validation.
4. Verifier for register bounds, type flow, control-flow and exception-handler consistency.
5. Interpreter for a documented initial opcode subset.
6. Execution engine, stack frames, exceptions, class initialization and method dispatch.

Do not enable application execution until parser fuzzing, verifier tests and interpreter conformance tests exist. DEX parsing must reject malformed offsets, integer overflow, truncated sections and invalid indices.
