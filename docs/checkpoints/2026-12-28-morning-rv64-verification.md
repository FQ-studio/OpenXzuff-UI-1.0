# 2026-12-28 — Morning RV64 verification checkpoint

## Repository state
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `feat/task-address-space-metadata-switch`
- PR: #20, open and draft; not merged.
- PR head at inspection: `ec99a63ff04abcb4fcf3212a1f1b130875c3343e`
- Base branch: `feat/gravity-ai-gail-arithmetic`
- No changes to `main`.

## Exact-head Actions evidence
Fetched pull_request-event runs for the exact PR head. Four workflows completed with conclusion `success`:
- RV64 S-Mode Kernel: run 52070810936.
- VisionFive 2 Kernel Readiness: run 52070810938.
- OpenXzuff UI Runtime, OS Contracts and 3D: run 52070811033.
- Win32 Gaming Gravity Backend Bridge: run 52070810942.

RV64 job `build-and-qemu-boot` (job 161004973489) reports all 11 steps successful: RV64 ecall adapter compile, host allocator tests, kernel ELF build, QEMU FDT dump, OpenSBI/QEMU UART RX injection and artifact upload.

The decoded job log was inspected. It contains OpenSBI v1.3, QEMU riscv-virtio, one HART, ACLINT timer at 10 MHz, RV64 S-mode entry, UART loopback, PLIC RX burst (4 bytes), bootstrap Sv39 isolation/W^X, allocator and heap smoke tests, S-mode trap save/restore, timer preemption/context switch, U-mode trap-stack switch, IPC mailbox round-trip, U-mode map/protect/unmap, W^X rejection, Yield/Exit and process-exit handle cleanup PASS markers. These are QEMU test assertions, not physical-board validation.

Artifact:
- `openxzuff-gravity-kernel-rv64-s-mode`
- ID: 17960042599
- Size: 99,824 bytes
- ZIP SHA-256: `42e9698928d03e6365e447bcb344b35a972e7c605a43aa17a76d2ae83e215ed1`

## Source audit at exact head
Fetched:
- `kernel/src/page_alloc.rs`
- `kernel/src/vm.rs`
- `kernel/src/scheduler.rs`
- `kernel/allocator-tests/src/lib.rs`
- `kernel/allocator-tests/tests/address_space_metadata.rs`
- `kernel/allocator-tests/tests/page_allocator_reinit.rs`

Confirmed allocator behavior:
- Fixed inventory: 16,384 pages / 64 MiB maximum.
- State is inferred from membership in `ledger` and `free_stack`.
- `alloc`, `alloc_in_range`, `free`, and `is_allocated` carry no owner or page-kind token.
- Transactional reinitialization preflights ranges and capacity before replacing the current inventory.
- VM user heap allocation, rollback and unmap still use generic allocator operations.
- VM still provisions static bootstrap roots/tables; no allocator-backed dynamic page-table hierarchy or independent process-root lifecycle exists.

Important metadata/API boundary:
- `address_space_metadata.rs` deliberately accepts the highest page-aligned SATP-encodable root address and states that physical ownership remains the caller's responsibility.
- SATP encodability is only a bit-width/alignment property. It does not prove that a page is managed RAM, allocated, page-table-kind, exclusively owned, initialized, or safe to install in SATP.
- Before dynamic root switching is enabled, introduce an allocator-issued page-table ownership handle (or equivalent validated token); do not treat a raw `usize` root as proof of ownership.

## Work completed in this session
- Rechecked live PR metadata and exact PR head.
- Queried all four Actions workflows for that exact SHA.
- Inspected the RV64 job steps and decoded QEMU job log.
- Inspected the allocator, VM, scheduler and relevant host tests.
- No kernel source change was made. No local Rust build was available through the GitHub connector in this session.
- This checkpoint is documentation only and must not be described as a code implementation or a fresh build.

## Next implementation gates
1. Design fixed-capacity per-page metadata and a typed owner/page-kind API without increasing early-boot allocation requirements.
2. Preserve allocator initialization transactionality, including metadata reset/commit.
3. Migrate VM allocation, every rollback branch and unmap to checked ownership handles.
4. Add negative tests for unmanaged root, free page, wrong owner, wrong kind, duplicate release and refcount errors.
5. Allocate and initialize page-table pages through the validated API; only then permit dynamic Sv39 roots and SATP installation.
6. Add teardown ordering and TLB invalidation/reclamation tests. SMP shootdown remains a separate requirement.

## Validation limits
- Exact-head CI and QEMU job log were inspected on 2026-12-28.
- VisionFive 2 workflow is host/contract validation; no physical board boot is established.
- QEMU run uses one HART; SMP TLB shootdown is not established.
- No claim of production stability or completed dynamic per-process address spaces.
