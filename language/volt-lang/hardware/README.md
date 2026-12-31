# volt.hardware — official Volt Lang plugin

**Plugin identity:** `volt.hardware`  
**Plugin ABI:** Volt Plugin C ABI v1  
**Hardware source extension:** `.vl`  
**RTL target contract:** SystemVerilog `.sv` only

This is a separately loadable official Volt plugin, built as a native module and
loaded through the existing versioned Volt plugin host:

```sh
volt-compiler --plugin ./volt-hardware-plugin.so --check program.xl
```

The plugin currently implements the ABI entry point and lifecycle handshake. It
reports `VHW001` after parsing to make successful loading observable in CI.

## Preserved author syntax

The syntax contract is recorded in
[HARDWARE-SYNTAX-REFERENCE.md](../HARDWARE-SYNTAX-REFERENCE.md). It includes
`import volt_hardware`, `include { ... }`, `chip`, `make`, and `use`.
Names and capitalization in that document are authoritative.

## Deliberate implementation boundary

This first integration does **not** claim to parse hardware declarations or
generate RTL. The current plugin event ABI does not expose source text or a
hardware AST, so emitting RTL from the callback would require inventing
information or bypassing the compiler's frontend contract. The plugin therefore
only proves its ABI registration and lifecycle integration.

Next implementation work must add a dedicated hardware AST/parser, semantic
checks for duplicate declarations and unresolved `use` references, and a
SystemVerilog emitter. It must reject underspecified designs rather than invent
ports, bus protocols, timing, or memory behavior. No `.v` output is permitted.
