# 2026-12-22 — Afternoon integration and verification

## Repository checkpoint
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Working branch: feat/task-address-space-metadata-switch
- Previous checkpoint: docs/checkpoints/2026-12-21-afternoon-reconciliation.md
- Inspected checkpoint commit: aca798f3aba324eb687dff7143c2e865ad626c6e (documentation-only commit).
- PR #20 remains open and draft; its scope is scheduler selection among the two already-provisioned bootstrap roots, not independent dynamic process VM allocation.
- A repository-wide recent-commit search surfaced merge commit 4ad2f709 (PR #39, Malaysian Malay/Indonesian seed corpora) on the repository history. It is separate from the inspected kernel branch checkpoint and is not represented as a kernel change here.

## Exact-commit Actions evidence
Fetched pull_request workflow runs for commit aca798f3aba324eb687dff7143c2e865ad626c6e:
- RV64 S-Mode Kernel #830, run 50741817605 — completed success.
- VisionFive 2 Kernel Readiness #711, run 50741817644 — completed success.
- OpenXzuff UI Runtime, OS Contracts and 3D #914, run 50741817606 — completed success.
- Win32 Gaming Gravity Backend Bridge #414, run 50741817622 — completed success.

## RV64 host tests and cross-build
RV64 job 156578562565 (build-and-qemu-boot) log was fetched and decoded:
- RV64 ecall adapter compilation step completed.
- cargo test --manifest-path kernel/allocator-tests/Cargo.toml:
  - library/unit suite: 159 passed, 0 failed;
  - address_space_metadata integration suite: 3 passed, 0 failed;
  - page_allocator_reinit integration suite: 1 passed, 0 failed;
  - doc tests: 0 tests.
- Kernel ELF build step completed successfully.
- QEMU FDT dump and OpenSBI/QEMU boot step completed successfully.
- Artifact openxzuff-gravity-kernel-rv64-s-mode uploaded: ID 17412297595, 99,818 bytes; SHA256 zip digest c5396a6fabe8d5f86108bf78bad576687e99948e0bf6562914b08479e9f444d9.

## QEMU serial assertions decoded from job log
Observed in the fetched serial log:
- OpenSBI v1.3; RV64 S-mode entry OK.
- FDT UART, PLIC and S-mode context discovery PASS.
- UART/PLIC MMIO mappings PASS; supervisor-only and non-executable.
- UART loopback PASS; PLIC dispatcher PASS; UART RX burst PASS (4 bytes: 5a,6b,7c,8d).
- Sv39 bootstrap roots distinct; U-mode probe mappings isolated.
- Kernel W^X permissions PASS; per-task supervisor trap stacks PASS (16 slots).
- Physical allocator initialized with managed pages 0x3efc; alloc/free smoke PASS.
- Kernel heap alloc/free smoke PASS.
- Scheduler, timer preemption, U-mode trap-stack switch and saved-frame resume PASS.
- IPC empty receive and mailbox round-trip PASS.
- U-mode map/protect/unmap and W^X rejection PASS.
- Yield context switch + Sv39 isolation PASS.
- Process-owned VFS handle checks PASS; exit cleanup remaining=0.
- U-mode Exit syscall + scheduler task exit PASS.
- QEMU platform reports HART count 1; no SMP/TLB shootdown claim.

## OpenXzuff Core evidence
Core job 156578562670:
- Root CTest: 19/19 passed, 100%, 0 failed.
- Xzuff Go/XEXE fixture and Gravity RV64 NDK build steps completed.
- Android ARM64 Xzuff Go/xgo cross-build/package steps completed.
- Gravity RV64 SDK/NDK packaging completed.
- Luau runtime build and source/package smoke steps completed.
- JavaScript host: 2/2 passed.
- Standard Lua host: 2/2 passed.
- OpenXzuff3D: 1/1 passed; render smoke and image verification steps completed.
- Non-fatal warnings observed in vendored Luau sources (bidi U+200E and unused parameters), plus Node.js deprecation notices.

## VisionFive 2 and Gravity Bridge
- VisionFive 2 job 156578562821: host smoke, strict-warning compilation, registered host tests and board-contract/readiness checks completed successfully. This is not physical hardware boot evidence.
- Gravity Bridge jobs 156578562575 and 156578562822: host mock bridge build/tests and RV64 U-mode adapter cross-compilation steps completed successfully.

## Source audit and implementation boundary
Fetched kernel/src/page_alloc.rs:
- PageAllocator still uses fixed arrays: free_stack and ledger, maximum 16,384 pages of 4 KiB (64 MiB).
- Allocation state is inferred from ledger membership and absence from free_stack.
- free(addr) checks alignment, managed membership, double-free and capacity, but has no owner, page-kind or reference-count validation.
- Transactional init preflight and preservation behavior remains present.
Fetched kernel/src/vm.rs:
- Bootstrap KERNEL_ROOT, USER_ROOT and intermediate tables remain static PageTable objects.
- SATP state is tracked for the two bootstrap roots.
- This is not dynamic per-process page-table allocation.
Fetched design document docs/design/rv64-physical-page-ownership-and-dynamic-sv39.md:
- Explicitly design-only; ownership/refcount metadata, dynamic roots, reclamation and multi-HART shootdown are not implemented.

## Verification boundaries
- GitHub Actions and decoded logs are the evidence source for this pass.
- No local host build, local RV64 cross-build or local QEMU run was performed in this environment.
- QEMU is a one-HART virtual platform. No physical VisionFive 2 boot or SMP validation is claimed.
- No source implementation changes were made in this pass; this checkpoint records verified state and next gates.
- Workflow success is not equivalent to full product stability or completion.

## Next gates
1. Add explicit per-page state/owner/kind/refcount metadata with checked allocation and release APIs.
2. Add adversarial host tests: wrong owner/kind, duplicate release, refcount underflow/overflow, allocator exhaustion and transactional rollback.
3. Implement allocator-backed page-table page allocation and zeroing with ownership validation.
4. Create two independent dynamic Sv39 roots transactionally and test U-mode isolation.
5. Validate SATP switching only to registered live roots, followed by single-HART TLB invalidation and teardown/reclamation.
6. Keep multi-HART shootdown and physical VisionFive 2 boot as separate later acceptance gates.
7. Preserve fail-stop behavior while improving U-mode breakpoint diagnostics (distinct failure ID, sepc and stval).

## Session integrity
The Actions run records, job step summaries, RV64 decoded job log, Core and VisionFive 2 job logs, allocator source, VM source and design document were inspected on 2026-12-22. The automation window is a target window, not evidence of a continuous three-hour execution.
