# 2026-11-30 — GNB v1 converter and verifier hardening

## Repository state

- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Branch: `feat/gravity-ai-gail-arithmetic`
- Pull request: #18, still open; no merge performed.
- Code head when this checkpoint was written: `8854be02590260678bf80e70c8f9a4059a4238f3`.
- PR base: `feat/fdt-ranges-root-translation`.

## Changes

1. Hardened `ai/gravity/tools/elf_to_gnb.cpp`:
   - Check ELF64 version, header sizes, program-header geometry and bounds.
   - Reject PT_DYNAMIC/PT_INTERP, unsupported segment flags, write-only and W+X PT_LOAD segments.
   - Validate PT_LOAD file bounds, virtual-address overflow, power-of-two alignment and ELF offset/address congruence.
   - Reject overlapping virtual memory ranges and entry points outside executable file-backed bytes.
   - Sort GNB segments by virtual address and preserve alignment congruence with zero-filled payload padding.
   - Verify GNB header/segment reserved fields, architecture/flags, table geometry, checksum, memory/payload bounds, alignment, W^X, non-overlap, zero padding and executable entry-point membership.
2. Added `ai/gravity/tests/gnb_negative_tests.py` with malformed ELF and GNB fixtures.
3. Extended `ai/gravity/tests/gnb_smoke.sh` to run valid conversion/verification and the negative validation suite.
4. Documented the canonical GNB v1 validation contract and explicit loader boundary in `ai/gravity/README-GNB.md`.

## Code commits

- `8ef47a0` — add malformed ELF/GNB negative fixtures.
- `4d9cbf7` — harden ELF PT_LOAD conversion and GNB verification.
- `d53e42e` — run negative fixtures in CI.
- `6008414` — document GNB validation contract.
- `8854be0` — simplify ordered virtual-range validation.

## Exact Actions evidence

The workflow run below tested the GNB implementation through commit
`6008414db0a761a0e4594b0cd9fe804ba6c54ff5`. The subsequent
`8854be0` change only removes an unused temporary and a redundant ordering
comparison; it has not yet received a distinct Actions result at checkpoint
time.

- Gravity AI GAIL/GNB PR run
  [#46366496683](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46366496683):
  **SUCCESS**. GAIL/GLPS CTest **2/2**; Clang/LLD generated an RV64 ELF;
  converter emitted an 8,216-byte GNB; verifier reported
  `GNB v1 verified: RV64 checksum and segment contract OK`; malformed
  ELF/GNB suite reported `GNB/ELF negative validation tests passed`.
- RV64 S-Mode Kernel PR run
  [#46366496700](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46366496700):
  **SUCCESS**. Host Rust tests **150 passed, 0 failed**; RV64 ecall adapter
  and kernel ELF build succeeded; OpenSBI/QEMU smoke passed. Serial assertions
  include FDT UART/PLIC MMIO identity mappings (supervisor-only, NX, shared
  roots), UART 16550 loopback, PLIC register access, four-byte UART RX burst,
  process-owned VFS capabilities, process-exit cleanup, timer preemption,
  U-mode Sv39 protection and IPC.
- VisionFive 2 readiness run
  [#46366496653](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46366496653):
  **SUCCESS**, host CTest and board contract checks. No physical-board boot
  is claimed.
- Win32 Gravity Bridge run
  [#46366496751](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46366496751):
  **SUCCESS**, host bridge tests and RV64 adapter cross-compile.
- OpenXzuff UI Runtime/Core run
  [#46366496759](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46366496759):
  still in progress when checked; no whole-workflow PASS is recorded here.

## Remaining boundaries

- The GNB loader is not implemented in Gravity Kernel. Conversion and format
  verification do not prove GNB mapping, BSS zero-fill, permission installation,
  relocation handling or execution.
- GAIL `load()` still validates a narrow grammar using substring checks; a
  tokenizer, parser and explicit AST remain to be implemented.
- GLPS remains deterministic lexical/script detection for 15 language IDs;
  it is not a trained multilingual model, general translator or open-ended
  neural chat system.
- Arithmetic is deterministic native C++, not neural inference.
- The kernel workflow still reports non-fatal Rust warnings. QEMU is a bounded
  smoke test, and VisionFive 2 checks are host/contract validation only.

## Next gates

1. Run the final GNB negative suite on exact latest PR head `8854be0`.
2. Add a grammar tokenizer/parser and AST for the supported `.gxk` subset.
3. Expand malformed GNB/ELF tests as the loader contract is finalized.
4. Implement the kernel GNB loader with checked user mappings, BSS zero-fill,
   W^X permissions, entry-point validation and process teardown.
5. Keep physical-board boot and general multi-process address spaces as
   separate validation gates.
