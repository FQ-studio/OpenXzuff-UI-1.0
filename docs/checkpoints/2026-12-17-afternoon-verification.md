# 2026-12-17 — Afternoon integration and verification checkpoint

## Repository and source baseline
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Working branch: `feat/task-address-space-metadata-switch`
- Verified checkpoint commit: `1b2d7b715e4e74dc800c1f02bf37fc3ccc1195c7`
- Parent: `cfdc92a8251b6a65edebb8ce5f9eb394c3528ddb`
- GitHub compare confirms exactly one commit ahead, one file changed: added `docs/checkpoints/2026-12-16-afternoon-verification.md` (63 lines). No kernel or Core source changes between these two commits.
- The 16 Dec checkpoint file was fetched and read from the repository. It records the first RV64 QEMU failure and that a failed-job retry had been requested.

## Exact-SHA Actions for 1b2d7b715e4e74dc800c1f02bf37fc3ccc1195c7
Pull-request event returned four completed successful workflows:
1. RV64 S-Mode Kernel #819 — run ID `49733508910`.
2. VisionFive 2 Kernel Readiness #696 — run ID `49733508911`.
3. Win32 Gaming Gravity Backend Bridge #406 — run ID `49733508912`.
4. OpenXzuff UI Runtime, OS Contracts and 3D #899 — run ID `49733508948`.
Push-event query returned no runs.

## RV64/QEMU retry evidence
- Run #819 job `build-and-qemu-boot`, job ID `153204969103`, completed SUCCESS.
- Decoded job log fetched; kernel ELF compilation completed successfully in release profile. Compiler reported 23 dead-code warnings (not build errors).
- Log shows QEMU/OpenSBI boot and these serial assertions:
  - FDT UART/PLIC discovery, routing and MMIO mapping.
  - UART 16550 loopback.
  - PLIC external interrupt dispatcher.
  - UART PLIC RX IRQ burst: source=a, count=4, bytes=5a,6b,7c,8d.
  - Sv39 bootstrap isolation, distinct kernel/user roots, W^X.
  - Per-task supervisor trap stacks (16 slots).
  - Physical page allocator and kernel heap alloc/free smoke tests.
  - S-mode trap save/restore.
  - Scheduler and RV64 timer preemption.
  - U-mode trap-stack switch, timer preemption and saved-frame resume.
  - Unknown syscall -ENOSYS.
  - IPC empty receive -EAGAIN and mailbox round-trip.
  - U-mode Sv39 map/protect/unmap and W^X rejection.
  - U-mode Yield context switch.
  - Process-owned VFS handle isolation.
  - Process exit handle cleanup: remaining=0.
  - U-mode Exit syscall + scheduler task exit.
- The QEMU harness's success condition explicitly required the UART RX burst marker, process exit handle cleanup marker, and U-mode Exit/scheduler task-exit marker. The job ended SUCCESS.
- This is a successful QEMU retry on the same source tree, not evidence of a source fix: compare confirms the only intervening commit was documentation. Therefore the 16 Dec failure is not yet root-caused and may be nondeterministic or environmental; do not call it fixed based on retry alone.
- QEMU success does not establish physical VisionFive 2 boot.

## Source audit and remaining limits
- Re-read `kernel/src/umode_trap.S`: the user probe includes many syscall assertions and ends with EXIT ecall followed by ebreak; a separate `.Lumode_probe_failed` label also executes ebreak. The two paths are not distinguished by the generic breakpoint report in the previous failure log.
- Re-read `kernel/src/syscall_abi.rs`: syscall IDs remain EXIT=0, SEND_MESSAGE=1, RECEIVE_MESSAGE=2, MAP_MEMORY=3, YIELD=4, UNMAP_MEMORY=7, PROTECT_MEMORY=8, OPEN=9, READ=10, WRITE=11, CLOSE=12. Errno constants include EAGAIN=-11, EFAULT=-14, ENOMEM=-12, ENOSYS=-38, EINVAL=-22.
- The five base syscall IDs match the C SDK contract recorded in the previous checkpoint; additional kernel extensions still need complete public header/documentation coverage.
- `kernel/src/vm.rs` remains on static bootstrap KERNEL_ROOT/USER_ROOT structures; no evidence of general dynamic per-process page-table allocation, ownership and reclamation was established.
- The current log includes allocator alloc/free smoke coverage, not a full per-process page-table lifecycle test.
- VisionFive 2 workflow SUCCESS is CI readiness/contract evidence only, not physical board boot.
- No source implementation was changed in this run. No local host/RV64 build or local QEMU was available in this execution environment. CI provided the observed host allocator, RV64 and QEMU evidence.

## Next actions
1. Instrument U-mode probe failure branches with distinct numeric/assertion IDs and print scause/sepc/stval so a recurrence identifies the exact assertion; retain the post-EXIT trap as a separate expected condition.
2. Repeat the RV64 QEMU workflow on unchanged source to establish repeatability; do not treat a successful retry as proof the earlier failure is fixed.
3. Add focused host tests for syscall argument/result and process-exit cleanup edge cases.
4. Publish syscall IDs 0..12 and register/errno semantics in a normative C/Rust ABI header/document.
5. After exit-path diagnosis, proceed to physical-page ownership and dynamic Sv39 root allocation/reclamation.
6. Keep physical VisionFive 2 boot as a separate hardware validation gate.

## Evidence boundary
Four exact-SHA PR workflows completed SUCCESS. The RV64 QEMU retry log includes the required UART interrupt, process cleanup and U-mode Exit markers. The original QEMU failure remains unexplained because no source change occurred between the failed and successful runs. No full stability, hardware boot, dynamic address-space lifecycle or product-completion claim is made.
