# 2026-12-24 — Afternoon integration and verification checkpoint

## Repository and revision
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Branch: feat/task-address-space-metadata-switch
- Checkpoint parent: 66353a536d5543e149c36792102215afecb9a385
- Branch lookup returned the expected feature branch.
- PR #20 remains open and draft; it is not merged. Its description limits this work to selecting already-provisioned bootstrap roots from process metadata, not dynamic per-process VM allocation.
- No kernel implementation source was changed in this verification pass.

## Fresh exact-SHA Actions
Fetched pull_request-event workflow runs for exact checkpoint SHA 66353a536d5543e149c36792102215afecb9a385. Four runs completed with conclusion success:
1. RV64 S-Mode Kernel — run 51263033789 (#832), job 158349433786.
2. VisionFive 2 Kernel Readiness — run 51263033838 (#713).
3. OpenXzuff UI Runtime, OS Contracts and 3D — run 51263033830 (#916), job 158349433966.
4. Win32 Gaming Gravity Backend Bridge — run 51263033802 (#416), jobs 158349434149 (RV64 adapter) and 158349434558 (host bridge).

## RV64 build and QEMU evidence
Decoded job 158349433786:
- RV64 release kernel build completed successfully in 4.95 seconds.
- 23 non-fatal Rust dead-code warnings were emitted.
- OpenSBI v1.3 entered RV64 S-mode; serial output reports RV64 S-mode entry: OK.
- FDT UART/PLIC discovery, translated UART ranges, PLIC S-mode context and UART interrupt route passed.
- UART and PLIC identity mappings are supervisor-only and non-executable.
- UART loopback passed (tx=5a, rx=5a).
- PLIC external interrupt dispatcher passed; UART RX interrupt burst passed with four bytes 5a,6b,7c,8d.
- Sv39 bootstrap roots are distinct; U-mode mappings isolated; kernel W^X reported text RX, rodata R, data RW.
- Per-task supervisor trap stacks: 16 slots, supervisor-only.
- Physical page allocator reported 0x3efc managed pages; alloc/free smoke passed.
- Heap alloc/free smoke passed.
- S-mode trap save/restore, cooperative scheduling, timer preemption, U-mode trap-stack switch, user SP preservation, timer resume and callee-saved/private-stack preservation passed.
- IPC EAGAIN and mailbox round-trip passed.
- U-mode map/protect/unmap and W^X rejection passed.
- U-mode Yield and Sv39 isolation passed.
- Process-owned VFS handle isolation passed; process exit cleanup remaining=0.
- U-mode Exit syscall and scheduler task exit passed.
- Artifact uploaded: ID 17632234160, size 99,820 bytes. URL: https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/51263033789/artifacts/17632234160
- QEMU reports one boot HART. This is not SMP validation.

## Core and bridge evidence
Decoded Core job 158349433966:
- OS contracts and Xzuff Go compiler test/build steps completed.
- RV64 bare-metal toolchain and Gravity RV64 NDK example build completed.
- Android ARM64 Xzuff Go/xgo cross-build and packaging completed.
- Gravity RV64 SDK/NDK packaging completed.
- Luau runtime build and source/package smoke steps completed.
- JavaScript CTest 2/2 passed.
- Lua CTest 2/2 passed.
- OpenXzuff3D CTest 1/1 passed.
- Rendered scene was produced and non-empty image verification completed.
- Node.js deprecation warnings were present; they did not fail the workflow.
Gravity bridge jobs completed successfully: RV64 U-mode adapter compile and host mock bridge build/test.
VisionFive 2 workflow completed successfully as readiness/host-contract CI only. It does not prove physical board boot.

## Source audit
Fetched current feature-branch files: kernel/src/page_alloc.rs, kernel/src/vm.rs, kernel/allocator-tests/src/lib.rs, and docs/design/rv64-physical-page-ownership-and-dynamic-sv39.md.
Allocator remains fixed-capacity (16,384 pages, 4 KiB each; 64 MiB), with free_stack and ledger arrays. Allocation state is inferred by array membership. Checked free validates alignment, managed membership and double-free. No explicit Process/Kernel/Shared owner, page kind, or reference count is implemented.
VM still uses static KERNEL_ROOT and USER_ROOT and static intermediate page-table pools. User heap mapping is bounded to the built-in user address space. Dynamic allocator-backed roots, general page-table reclamation and multi-HART TLB shootdown are not established.
The design document is explicitly design-only. Existing Sv39 QEMU checks cover the two bootstrap roots, not arbitrary dynamically allocated roots.

## Decisions and limitations
- All four exact-SHA Actions workflows passed; no failing step was found to justify a speculative source patch.
- No local host build was run; host and cross-build evidence comes from GitHub Actions.
- No physical VisionFive 2 boot was run.
- No dynamic Sv39 or ownership-aware allocator implementation is claimed.
- No PR merge was performed.
- This verification does not claim continuous three-hour execution.

## Next engineering gates
1. Add explicit per-page state, owner, kind and checked reference count while preserving transactional allocator initialization.
2. Add tests for wrong owner, wrong kind, duplicate release, refcount underflow/overflow, exhaustion and rollback.
3. Add allocator-backed page-table allocation/zeroing and transactional address-space creation.
4. Register live address-space handles before SATP switching; validate ownership and lifecycle, not only PPN alignment.
5. Test two independent dynamic roots, private mappings, teardown and single-HART TLB invalidation in QEMU.
6. Keep SMP shootdown and physical VisionFive 2 boot as separate future gates.

## Evidence timestamp
GitHub job logs include UTC timestamps on 2026-12-23. This checkpoint was created during the 2026-12-24 verification session and records those exact-source results.