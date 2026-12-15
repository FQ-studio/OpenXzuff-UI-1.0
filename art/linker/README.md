# RV64 dynamic linker

Planned components:

- ELF64 little-endian RISC-V validation.
- Program-header and segment validation.
- GLCA-backed memory mapping and page permissions.
- Dynamic section parsing, symbol lookup and dependency graph.
- R_RISCV relocation support required by the selected toolchain.
- RELRO, executable permission policy and unload/lifetime rules.
- `dlopen`, `dlsym`, `dlclose` compatibility surface.

Do not load untrusted shared objects until relocation bounds, symbol versions, dependency handling and memory protections are tested.
