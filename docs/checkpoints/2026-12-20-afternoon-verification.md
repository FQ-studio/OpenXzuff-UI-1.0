# 2026-12-20 — Afternoon integration and verification checkpoint

## Repository state
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Branch: feat/task-address-space-metadata-switch
- PR #20: open, draft, mergeable; not merged.
- Verified PR head: 5989a66db6c693b2c558c6995340d5b60ab4fb17
- Previous recorded checkpoint/source: c516f117c5c81d02711558356a5e28dbf0ef0c23
- Git compare: 5 commits ahead, 0 behind; changed files:
  - docs/checkpoints/2026-12-18-afternoon-verification.md (added)
  - docs/design/rv64-physical-page-ownership-and-dynamic-sv39.md (added)
  - kernel/allocator-tests/src/lib.rs (modified)
  - kernel/allocator-tests/tests/page_allocator_reinit.rs (modified)
  - kernel/src/page_alloc.rs (modified)

## Exact-head GitHub Actions
Fetched workflow runs for exact head 5989a66db6c693b2c558c6995340d5b60ab4fb17:
- RV64 S-Mode Kernel #828, run 50575161244 — completed SUCCESS.
- VisionFive 2 Kernel Readiness #709, run 50575161267 — completed SUCCESS.
- OpenXzuff UI Runtime, OS Contracts and 3D #912, run 50575161248 — completed SUCCESS.
- Win32 Gaming Gravity Backend Bridge #412, run 50575161260 — completed SUCCESS (host mock and RV64 adapter jobs).
- Push-event query returned zero runs.

## RV64 host tests, cross-build and QEMU evidence
RV64 job ID: 156055785526; all nine substantive workflow steps completed successfully:
- RV64 ecall adapter compilation.
- Host allocator tests.
- Kernel ELF release build.
- QEMU virt FDT dump.
- OpenSBI/QEMU boot and UART RX interrupt injection.
- Kernel and serial-log artifact upload.

Decoded job log inspected. Host test command ran 159 tests: 159 passed, 0 failed. Additional integration suites reported 3 passed, 1 passed, and an empty 0-test target respectively. Two new allocator transactional-reinitialization tests passed:
- invalid_reinitialization_preserves_the_existing_allocator_pool
- page_inventory_capacity_failure_preserves_the_existing_pool

RV64 release profile finished successfully. QEMU serial assertions observed:
- OpenSBI v1.3; RV64 S-mode entry.
- FDT UART and PLIC discovery, S-mode context and routing.
- UART loopback and PLIC RX burst: source=a, count=4, bytes=5a,6b,7c,8d.
- Sv39 bootstrap isolation, distinct bootstrap kernel/user roots and W^X.
- Per-task supervisor trap stacks: 16 slots.
- Physical allocator and heap alloc/free smoke.
- S-mode trap save/restore and cooperative scheduler.
- Timer preemption (3 interrupts), U-mode trap-stack/user-SP preservation and U-mode saved-frame resume.
- Unknown syscall -ENOSYS, IPC empty receive and mailbox round-trip.
- U-mode memory map/protect/unmap and W^X rejection.
- Yield/context isolation.
- Process-owned VFS isolation and exit cleanup (remaining=0).
- U-mode Exit syscall and scheduler task exit.

This proves the listed one-hart QEMU smoke path, not physical-board boot or long-duration stability.

## OpenXzuff Core and Gravity bridge
OpenXzuff Core run 50575161248, job 156055785782, all listed steps completed successfully:
- OS contracts and Xzuff Go/Coder Checker tests.
- XEXE fixture compile.
- RV64 bare-metal NDK example.
- Android ARM64 Xzuff Go/xgo cross-build and packaging.
- Gravity RV64 SDK/NDK packaging.
- Luau build, source smoke and package smoke.
- JavaScript CTest: 2/2 passed.
- Lua CTest: 2/2 passed.
- OpenXzuff3D CTest: 1/1 passed.
- Render smoke and rendered-image verification.
- Artifact uploaded: ID 17345251661, 1,700,658 bytes.
Warnings were present in vendored Luau sources (including bidi-character warnings) and Node deprecation notices; they did not fail this workflow.

Gravity bridge run 50575161260:
- Host bridge CTest: 2/2 passed.
- RV64 U-mode adapter cross-compile job completed SUCCESS.

VisionFive 2 run 50575161267 is host/contract readiness only; no physical VisionFive 2 boot is established.

## Source audit and architecture boundary
- Fetched current kernel/src/page_alloc.rs. Allocator remains fixed-capacity (16,384 pages / 64 MiB) with free_stack and ledger; ownership/role/refcount metadata is not implemented.
- init() now validates ranges and preflights unique eligible page count before replacing the live pool. Tests cover invalid-address and capacity-failure reinitialization preserving an existing allocation/pool.
- The design document docs/design/rv64-physical-page-ownership-and-dynamic-sv39.md is explicitly design-only. It specifies proposed page state/owner/kind/refcount, transactional root creation, shared kernel mapping policy, teardown/TLB ordering and phased acceptance tests.
- Fetched vm.rs still uses static bootstrap KERNEL_ROOT and USER_ROOT. switch_to_root only accepts those roots. The allocator change is not dynamic page-table allocation and does not deliver independent per-process roots.
- Fetched umode_trap.S and trap.rs: U-mode assertion-failure and post-Exit breakpoint diagnostics remain insufficiently distinguished. Current successful QEMU run does not identify the cause of the earlier intermittent failure.
- No source fix was made in this pass beyond the already-landed changes present on the current branch; this checkpoint records and audits them.

## Validation limits
- No local build or local QEMU was run in this environment. Build/test evidence comes from exact-head GitHub Actions logs.
- No physical VisionFive 2 boot.
- No multi-hart TLB shootdown.
- No dynamic per-process Sv39 roots, page-table ownership/refcounting or full reclamation.
- CI success does not establish full product stability or completion.

## Next engineering gates
1. Add unique U-mode failure IDs and separate post-Exit sentinel diagnostics; include sepc/stval while preserving fail-stop behaviour.
2. Repeat QEMU on unchanged source to assess reproducibility.
3. Implement explicit physical-page state/owner/kind metadata with checked APIs and tests before allocating page-table pages dynamically.
4. Add allocator-backed page-table primitives, transactional dynamic roots and at least two isolated U-mode address spaces.
5. Verify SATP lifecycle, single-hart TLB invalidation, teardown and reclamation.
6. Re-run host, RV64, QEMU and full Core workflows after each implementation change.
7. Physical VisionFive 2 boot remains a separate hardware gate.

## Session integrity
Evidence in this checkpoint was obtained by fetching PR metadata, exact-head workflow runs, job steps/logs, source files and the design document on 2026-12-20. It does not claim a continuous three-hour session, local execution, physical-board boot or complete/stable product status.
