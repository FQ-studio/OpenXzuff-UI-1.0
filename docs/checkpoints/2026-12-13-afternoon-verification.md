# 2026-12-13 — Afternoon integration and verification checkpoint

## Repository and verified source baseline
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `feat/task-address-space-metadata-switch`
- Latest source implementation explicitly identified by the prior checkpoint: `74718dcee9d268143280b722da474b7740d077d7` (`fix(kernel): report reserved-memory FDT errors`).
- Documentation checkpoint commit recorded on 2026-12-11: `62becc36befb0ac9235fb1a38e747dae21f23654`.
- The 2026-12-11 checkpoint file was fetched and read back. No 2026-12-12 checkpoint file exists at the expected path (GitHub returned 404).
- This run did not establish a newer kernel source SHA or a new source-code change. Do not describe the 2026-12-10 CI results as newly run on 2026-12-13.

## Exact-SHA GitHub Actions evidence
Fetched pull_request-event runs for source SHA `74718dcee9d268143280b722da474b7740d077d7`. Four runs are completed/success:
1. RV64 S-Mode Kernel — run `48184515751` (#804), job `build-and-qemu-boot`, job ID `147895890014`.
2. VisionFive 2 Kernel Readiness — run `48184515819` (#665).
3. OpenXzuff UI Runtime, OS Contracts and 3D — run `48184515784` (#864).
4. Win32 Gaming Gravity Backend Bridge — run `48184515857` (#396), host mock and RV64 U-mode ecall adapter jobs.

These are the latest exact-source evidence verified in this run; their run timestamps are 2026-12-08 UTC, not 2026-12-13. A query for push-event runs on the later documentation-only SHA `76f0e23c27597bbd7877421be65c77ebddef99bf` returned no runs. The earlier checkpoint's pull_request-event runs on that documentation SHA were also re-fetched and returned success, but they do not represent a new kernel implementation.

## QEMU job log independently inspected
Fetched decoded log for job `147895890014`. The job reports all nine steps completed/success, including:
- Compile RV64 U-mode ecall adapter.
- Run host allocator tests.
- Build kernel ELF.
- Dump QEMU virt FDT.
- Boot OpenSBI and inject UART RX interrupt in QEMU.
- Upload kernel and serial log.

The decoded log contains the actual QEMU serial output:
- `OpenSBI v1.3`
- `RV64 S-mode entry: OK`
- FDT UART and PLIC discovery and translated MMIO mapping PASS lines.
- `UART 16550 loopback: PASS; tx=5a; rx=5a`
- `UART PLIC RX IRQ burst: PASS; source=a; count=4; bytes=5a,6b,7c,8d`
- `Sv39 bootstrap page tables: PASS; U-mode mappings isolated`
- `Sv39 kernel/user address spaces: PASS; distinct roots and U-only probe mappings`
- `Sv39 kernel W^X section permissions: PASS; text=RX rodata=R data=RW`
- Physical page allocator alloc/free and heap alloc/free smoke PASS.
- S-mode trap save/restore, cooperative scheduling and timer preemption PASS.
- U-mode syscall, Sv39 map/protect/unmap, W^X rejection, yield/isolation, IPC mailbox, VFS handle ownership and exit cleanup PASS.

The log also shows 23 Rust dead-code warnings during the kernel build; they were non-fatal in this workflow. Track these as warning debt, not as a build failure.

## Artifact metadata
- Artifact: `openxzuff-gravity-kernel-rv64-s-mode`
- Artifact ID: `16229290402`
- Size: 99,329 bytes
- SHA-256: `f341602cf8724ef7d60594087af8ba6471cf18aaa3c77536744356f34815342e`
- Artifact was not downloaded and independently unpacked during this run; evidence comes from decoded job log and GitHub artifact metadata.

## Source inspection and architecture boundary
Fetched `kernel/src/main.rs` and `kernel/src/vm.rs` from `feat/task-address-space-metadata-switch`.
- `main.rs` contains the QEMU UART RX interrupt handler and deferred task-context verification path.
- `vm.rs` constructs static bootstrap `KERNEL_ROOT` and `USER_ROOT` tables.
- `switch_to_root` is explicitly documented to accept only roots provisioned by the bootstrap VM; dynamic process-owned roots are not yet accepted.
- User heap mapping is still a bounded built-in arena/window. This is not a general dynamic per-process address-space allocator.
- Existing QEMU isolation assertions establish two distinct bootstrap roots and U-only probe mappings; they do not prove arbitrary process root allocation, ownership, teardown or reclamation.
- FDT reserved-memory parsing is present, but this run did not add or execute new malformed/duplicate/overlap/rollback tests.

## Validation boundaries
- Host allocator tests, RV64 kernel ELF build and OpenSBI/QEMU smoke have exact-source CI evidence from 2026-12-08.
- VisionFive 2 workflow is hosted host/contract validation, not physical board boot.
- OpenXzuff Core workflow validates its listed build/test/package/render steps; it does not prove every product feature complete.
- No local build or QEMU execution was possible through the available connected GitHub operations in this run.
- No source-code fix was made because no new failing source test was established.
- No claim of a continuous three-hour session, fresh 2026-12-13 CI, physical-board boot or full product stability.

## Next engineering gates
1. Add malformed, duplicate, overlap and transactional rollback tests for FDT reserved-memory parsing.
2. Implement explicit physical-page ownership and page-table-page allocation/free lifecycle.
3. Add dynamic independent Sv39 roots per process.
4. Verify SATP switch, scheduler integration, TLB invalidation and process teardown/reclamation.
5. Integrate XEXE loading into process lifecycle, including segment mapping, BSS and relocation validation.
6. Re-run host, RV64 S-Mode/QEMU and full Core workflows on the changed source SHA.
7. Physical VisionFive 2 boot remains a separate hardware gate.

## Session integrity
This checkpoint records fresh GitHub reads performed on 2026-12-13: branch lookup, prior checkpoint readback, exact-SHA workflow-run queries, workflow job/step metadata, decoded RV64 QEMU job log, artifact metadata and source-file inspection. The verified implementation and successful CI evidence predate this run. No kernel source was modified.
