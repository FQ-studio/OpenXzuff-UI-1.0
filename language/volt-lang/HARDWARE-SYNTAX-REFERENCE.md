# Volt Lang Hardware — Authoritative Syntax Notes

**Status:** syntax preserved from the language author's existing design. This document records the known declarations; it does not claim that the RTL generator is implemented.

## File model

- Hardware source files use `.vl`.
- Hardware modules are connected from the main source with `import volt_hardware`.
- Additional hardware files are included using `include { file_name.vl }`.
- RTL output is **SystemVerilog `.sv` only**. Do not emit Verilog `.v`.

## Multi-file connection

```volt
import volt_hardware;
include { LPVDR_1.vl FQ_TS.vl }

chip FQ_Chip {
    type: CHIP
    use LPVDR_1
    use FQ_TS
}
```

## Hardware component declaration

```volt
make LPVDR_1 {
    type: RAM
    Capacity: 32GB
    width: 8bit
    clock: 10GHz
}
```

## Storage component declaration

```volt
make FQ_TS {
    type: STORAGE
    Capacity: 1TB {
        1-bit storage = multiply 8T
    }
}
```

## Reserved syntax and constraints

- `import volt_hardware` selects the Hardware section.
- `include { ... }` connects separate `.vl` hardware source files.
- `chip` declares a chip-level composition.
- `make` declares a hardware component.
- `use` adds a declared component to a chip composition.
- `type`, `Capacity`, `width`, and `clock` are preserved with the author's capitalization.
- The RTL generator target is SystemVerilog only: `.sv`.

## Implementation requirements

The compiler must parse these declarations without changing their spelling or meaning. The RTL generator must validate component references, reject duplicate declarations and unresolved `use` names, and emit synthesizable SystemVerilog only when the hardware semantics are sufficiently specified. It must not silently invent pin maps, bus protocols, timing constraints, or memory behavior.
