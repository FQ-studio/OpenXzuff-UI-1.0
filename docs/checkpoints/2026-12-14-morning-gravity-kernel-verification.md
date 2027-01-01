# 2026-12-14 — Morning Gravity Kernel verification checkpoint

## Repository state
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `feat/task-address-space-metadata-switch`
- PR: #20, open and Draft; base `feat/gravity-ai-gail-arithmetic`.
- Exact PR head inspected: `f029d8a18d92d61d8170db5f0801b5628f091925`.
- No merge into `main`; no source changes made in this checkpoint.

## Exact-head GitHub Actions
Fetched pull_request-event workflow runs for the exact PR head. All four completed successfully:
- RV64 S-Mode Kernel #815 — run `49078625520`, job `build-and-qemu-boot`.
- VisionFive 2 Kernel Readiness #684 — run `49078625519`, host smoke/board contract job.
- Win32 Gaming Gravity Backend Bridge #402 — run `49078625531`, both host mock and RV64 U-mode adapter jobs.
- OpenXzuff UI Runtime, OS Contracts and 3D #887 — run `49078625532`, build job.

The push-event query for this exact head returned no runs. The PR-event runs above are the applicable exact-head evidence.

## RV64 host tests and QEMU log
Decoded the complete Actions job log for job ID `150968333006`.
Host test summaries:
- Allocator/FDT suite: 159 passed, 0 failed.
- Address-space metadata integration suite: 3 passed, 0 failed.
- Page allocator reinitialization suite: 1 passed, 0 failed.
- A zero-test target also completed successfully.
- Kernel build emitted 23 non-fatal Rust warnings, including dead-code and unnecessary-unsafe warnings.

RV64 kernel ELF build and OpenSBI/QEMU smoke steps completed successfully. The decoded serial output contains:
- `OpenSBI v1.3`, `RV64 S-mode entry: OK`.
- FDT UART discovery and ancestor-ranges translation; UART/PLIC supervisor-only, non-executable identity mappings.
- UART 16550 loopback PASS and UART PLIC RX burst PASS (four bytes).
- Sv39 bootstrap roots isolated; kernel/user roots distinct; kernel W^X PASS.
- Physical page allocator and heap alloc/free smoke PASS.
- S-mode trap GPR save/restore, cooperative scheduler, timer preemption and stack context switch PASS.
- U-mode trap-stack switch and timer resume PASS.
- Unknown syscall `-ENOSYS`, Yield/Exit, IPC mailbox round-trip and empty receive `-EAGAIN` PASS.
- U-mode Sv39 map/protect/unmap and W^X rejection PASS.
- Process-owned VFS handle isolation and exit cleanup PASS.

This is QEMU `riscv-virtio` emulation evidence, not a physical VisionFive 2 boot.

## Source inspection
Fetched the PR-head versions of `kernel/src/fdt.rs`, `kernel/src/memory.rs`, and `kernel/allocator-tests/src/lib.rs`.
- FDT memory parsing stages changes in a copied `MemoryMap` and commits the staged map only after the complete parse succeeds.
- Reserved-memory parsing requires one root, matching address/size cell declarations, empty `ranges`, and static `reg` tuples for enabled children.
- Duplicate `reg` properties are rejected.
- Tests include static carveout reservation, disabled child handling, duplicate `reg`, non-empty `ranges`, and rollback/no-partial-mutation.
- MemoryMap is fixed-capacity and copyable; bounded RAM inventory and allocator-capacity failure have host tests.
- Dynamic independent process-owned Sv39 root allocation, physical page ownership/reclamation, and full SATP/TLB teardown lifecycle remain unimplemented.

## Remaining engineering gates
1. Reduce the 23 kernel compiler warnings by distinguishing intentional platform hooks from genuinely unused code; avoid blanket warning suppression.
2. Add FDT coverage for malformed tuple arithmetic, reserved-map overflow/terminator edge cases, and reservation-capacity exhaustion.
3. Define explicit physical-page ownership and page-table-page allocation/free lifecycle.
4. Implement dynamic independent Sv39 roots, then test SATP switch, TLB invalidation and teardown/reclamation.
5. Keep physical VisionFive 2 boot as a separate hardware validation gate.

## Evidence boundary
This checkpoint is documentation of GitHub source, exact-head Actions metadata, and the decoded RV64 job log inspected on 2026-12-14. No local build was run. No physical-board boot is claimed.