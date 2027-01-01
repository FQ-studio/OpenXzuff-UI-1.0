# volt.hardware — official Volt Lang plugin

**Plugin identity:** volt.hardware  
**Plugin ABI:** Volt Plugin C ABI v1  
**Hardware source extension:** .vl  
**RTL output:** SystemVerilog .sv only

The plugin is a separately loadable native Volt plugin:

```sh
volt-compiler --plugin ./volt-hardware-plugin.so --check program.xl
```

The ABI module is dynamically loaded by the compiler and now receives both `AFTER_PARSE` and `AFTER_SEMANTIC_ANALYSIS` lifecycle events. ABI v1 does not expose the parsed hardware AST to plugins, so this confirms lifecycle integration but not hardware declaration semantic analysis. The dedicated hardware frontend remains exposed by the `volt-hardware-check` executable:

```sh
volt-hardware-check design.vl --emit-sv design.sv
```

## Implemented frontend scope

- Tokenizes the preserved .vl hardware syntax.
- Parses import volt_hardware, include blocks, make and chip declarations.
- Extracts component type and chip use references.
- Rejects malformed declarations, missing component types, duplicate names, duplicate use entries and unresolved component references.
- Emits deterministic SystemVerilog hierarchy with explicit black-box component declarations and chip-level instances.

The emitted black-box modules are structural placeholders, not functional RAM, storage, CPU or GPU implementations. They deliberately contain no invented ports, clocks, protocols, timing behavior or memory semantics. The emitter therefore proves parsing, reference validation and .sv hierarchy generation, not synthesizable functional IP.

## Preserved author syntax

See HARDWARE-SYNTAX-REFERENCE.md for the authoritative syntax and capitalization, including import volt_hardware, include, chip, make and use.

## Remaining production requirements

The next implementation increments must add explicit port/interface declarations, width and clock-domain semantics, memory behavior, hardware AST integration with the compiler plugin event contract, synthesizability checks, simulation and verification hooks, and synthesis-tool integration. Do not claim CPU/GPU RTL is complete until those behaviors are implemented and validated.
