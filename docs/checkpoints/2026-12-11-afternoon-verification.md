# 2026-12-11 — Afternoon integration and verification checkpoint

## Repository and checkpoint continuation
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `feat/task-address-space-metadata-switch`
- Verified source commit: `76f0e23c27597bbd7877421be65c77ebddef99bf`
- Previous checkpoint: `docs/checkpoints/2026-12-10-afternoon-verification.md`
- PR #20 remains the active Draft workstream; this checkpoint does not merge it.
- No source-code changes were made in this session.

## Fresh Actions runs fetched for the exact source SHA
All four pull_request-event workflow runs report completed/success:

1. RV64 S-Mode Kernel — run `48490682891` (#805), job `build-and-qemu-boot`.
   Steps individually reported completed/success: RV64 ecall adapter compile, host allocator tests, kernel ELF build, QEMU virt FDT dump, OpenSBI boot plus UART RX interrupt injection, artifact upload.
2. VisionFive 2 Kernel Readiness — run `48490682896` (#667), job `Host smoke tests and VisionFive 2 contract checks`.
   Host build, strict-warning compilation, registered host tests, documented RV64 boot-contract/board gates completed successfully. This is not physical-board boot.
3. OpenXzuff UI Runtime, OS Contracts and 3D — run `48490682988` (#866), job `build`.
   31 substantive build/test/package/render steps completed successfully, including OS contracts, Xzuff Go compiler tests, XEXE fixture, RV64 NDK example, Android ARM64 xgo, Luau, JavaScript, Lua, OpenXzuff3D, render and image verification.
4. Win32 Gaming Gravity Backend Bridge — run `48490682921` (#397`).
   Both host mock bridge tests and real RV64 U-mode ecall adapter cross-compile jobs completed successfully.

## QEMU serial-log evidence inspected
Fetched the complete job log for RV64 job ID `148960533281`. The workflow explicitly grepped required serial-log assertions, then the log printed the corresponding successful output. Observed lines include:
- `RV64 S-mode entry: OK`
- FDT UART/PLIC discovery, S-mode context selection and timebase parse.
- UART and PLIC supervisor-only MMIO mappings.
- `UART 16550 loopback: PASS`
- `UART PLIC RX IRQ burst: PASS; source=a; count=4; bytes=5a,6b,7c,8d`
- `Sv39 bootstrap page tables: PASS; U-mode mappings isolated`
- `Sv39 kernel/user address spaces: PASS; distinct roots and U-only probe mappings`
- `Sv39 kernel W^X section permissions: PASS; text=RX rodata=R data=RW`
- Physical page allocator and heap allocation/free smoke tests.
- S-mode trap save/restore, cooperative scheduling and timer preemption.
- Process-owned VFS handle isolation and exit cleanup.
- U-mode syscall, IPC, memory map/protect/unmap, W^X rejection and Sv39 isolation tests.

The log also contains an earlier expected marker `FDT UART MMIO window: ... pending Sv39 mapping` from discovery diagnostics; subsequent serial output explicitly reports successful Sv39 UART/PLIC mappings. Do not treat that early diagnostic as proof that MMIO mapping remains pending.

## QEMU artifact
- Artifact name: `openxzuff-gravity-kernel-rv64-s-mode`
- Artifact ID: `16375131069`
- Size: 99,319 bytes
- ZIP SHA-256: `d88f9b4599649817d1799a5c1478a610e26645679a429c843d96b6c5e3d1f6f8`
- Created: 2026-12-10T06:51:34Z
- Expires: 2027-01-09T06:51:33Z
- Run: `48490682891`

The job log itself was inspected, including serial output and artifact upload. The artifact ZIP was not downloaded and independently unpacked in this session.

## Source inspection and remaining VM limitation
Fetched `kernel/src/vm.rs`, `kernel/src/fdt.rs` and `kernel/src/main.rs` from the work branch.
- VM currently constructs static bootstrap `KERNEL_ROOT` and `USER_ROOT` page tables.
- `switch_to_root` accepts only the two roots provisioned by bootstrap; arbitrary process-owned roots are explicitly rejected until allocator/teardown lifecycle exists.
- User heap mapping remains bounded to a built-in arena/window, not a general per-process address-space allocator.
- FDT reserved-memory and PLIC discovery code is present.
- FDT error diagnostic match includes `FdtError::ReservedMemory`.

## Validation boundaries
- RV64 S-Mode ELF build, OpenSBI/QEMU boot and UART RX burst assertions have direct Actions log evidence.
- The QEMU job log demonstrates the listed kernel smoke assertions; this is not physical VisionFive 2 validation.
- VisionFive 2 workflow is host/contract validation only.
- Core workflow success does not imply every product feature is complete.
- No local build was executed in this environment.
- No kernel source fix was necessary or applied in this pass.

## Next engineering gates
1. Add and run negative FDT reserved-memory tests: malformed tuples, duplicate roots, overlap and reservation rollback.
2. Implement physical-page ownership and allocation/free lifecycle for page-table pages.
3. Allocate independent dynamic Sv39 roots per process; add SATP switch, TLB invalidation and teardown tests.
4. Integrate XEXE loading into the process lifecycle with segment mapping, BSS and relocation validation.
5. Re-run host, RV64 S-Mode/QEMU and full Core workflows after code changes.
6. Physical VisionFive 2 boot remains a separate hardware gate.

## Session integrity
This checkpoint is based on fetched repository source, prior checkpoint contents, exact-SHA Actions run/job metadata and the RV64 QEMU job log. It does not claim a continuous three-hour session, local build, physical-board boot, or independent artifact extraction.
