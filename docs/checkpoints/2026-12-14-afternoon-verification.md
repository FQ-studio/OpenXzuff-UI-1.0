# 2026-12-14 — Afternoon integration and verification checkpoint

## Repository baseline
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `feat/task-address-space-metadata-switch`
- Prior checkpoint: `docs/checkpoints/2026-12-13-afternoon-verification.md`
- Prior checkpoint source baseline: `74718dcee9d268143280b722da474b7740d077d7`
- Documentation commit examined by this run: `f029d8a18d92d61d8170db5f0801b5628f091925`
- Branch search confirmed the work branch exists.
- Prior checkpoint fetched and read back successfully.

## New exact-SHA GitHub Actions evidence
Fetched pull_request-event workflow runs for documentation SHA `f029d8a18d92d61d8170db5f0801b5628f091925`. Four runs completed successfully:

1. RV64 S-Mode Kernel — run `49078625520` (#815), job `build-and-qemu-boot`, job ID `150968333006`.
2. VisionFive 2 Kernel Readiness — run `49078625519` (#684), job ID `150968332906`.
3. OpenXzuff UI Runtime, OS Contracts and 3D — run `49078625532` (#887), job ID `150968333119`.
4. Win32 Gaming Gravity Backend Bridge — run `49078625531` (#402), jobs `150968332772` (RV64 U-mode adapter cross-compile) and `150968333032` (host mock bridge build/test).

Push-event query for this SHA returned no runs. These are PR-event runs on the documentation checkpoint SHA; they validate the checked-out tree at that SHA, but the checkpoint itself contains documentation only and does not represent a new kernel implementation.

## Job-step verification
- RV64 S-Mode: all listed steps completed successfully, including host allocator tests, RV64 kernel ELF build, QEMU FDT dump, OpenSBI boot + UART RX interrupt injection, and artifact upload.
- VisionFive 2 readiness: host contract/smoke build, strict-warning compile, registered host tests and RV64 boot-contract gates all completed successfully. This is not physical-board boot.
- Core: OS contracts, Xzuff Go compiler/tests, XEXE fixture, RV64 bare-metal NDK example, Android ARM64 cross-build, Luau, JavaScript, Lua, OpenXzuff3D build/tests/render verification and artifact upload all completed successfully.
- Gravity bridge: RV64 U-mode ecall adapter cross-compile and host mock backend bridge build/tests both completed successfully.

## QEMU serial log independently inspected
Fetched decoded job log for job `150968333006`. The log contains actual serial output:
- OpenSBI v1.3; platform `riscv-virtio,qemu`; next mode S-mode.
- `RV64 S-mode entry: OK` and SBI console.
- FDT UART/PLIC discovery, S-mode context and UART interrupt route.
- UART loopback PASS and UART PLIC RX burst PASS (source a, four bytes 5a/6b/7c/8d).
- Sv39 bootstrap and distinct kernel/user roots; W^X section permissions.
- Physical page allocator and kernel heap alloc/free smoke.
- S-mode trap save/restore, cooperative scheduling, timer preemption.
- U-mode syscall, Sv39 map/protect/unmap, W^X rejection, yield/isolation, IPC, VFS ownership and process-exit handle cleanup.
- The workflow shell explicitly greps for these expected serial assertions before upload.

Artifact:
- Name: `openxzuff-gravity-kernel-rv64-s-mode`
- ID: `16660219821`
- Size: 99,412 bytes
- ZIP SHA-256: `9547488ddc01d7da30431d3f315e50faaaf082fe902015f82578ea8f8d69114a`
- The artifact was uploaded successfully. It was not downloaded and independently unpacked in this run.

## Source inspection and architectural boundary
Fetched `kernel/src/vm.rs` and `kernel/src/main.rs` from the work branch.
- VM remains described in source as Sv39 bootstrap plus a bounded dynamic heap arena for one built-in U-mode task.
- Static `KERNEL_ROOT`, `USER_ROOT`, and associated level tables remain the bootstrap structures.
- Source defines a bounded 2 MiB user heap window.
- The available source does not establish a general dynamic per-process root allocator, ownership of arbitrary page-table pages, full teardown/reclamation or multi-process SATP lifecycle.
- QEMU distinct-root/U-only-probe assertions verify the two bootstrap roots; do not overstate them as general process address-space support.
- Existing QEMU run is genuine CI evidence, but it is not a physical VisionFive 2 boot.

## Validation boundaries
- Exact-SHA PR-event Actions for the checkpoint SHA succeeded across RV64/QEMU, VisionFive 2 host readiness, OpenXzuff Core and Gravity bridge.
- No push-event run was returned for this SHA.
- No local build was executed in this environment; connected GitHub CI supplied the build/test evidence.
- Artifact metadata and upload digest were read from job log; archive contents were not independently unpacked.
- No kernel source fix was made because no new failing test was established.
- No claim of physical-board boot or full kernel/product stability.

## Next engineering gates
1. Add FDT malformed, duplicate, overlap and transactional rollback regression tests.
2. Implement explicit physical-page ownership and page-table-page allocation/free lifecycle.
3. Add dynamic independent Sv39 roots per process.
4. Verify SATP switching, scheduler integration, TLB invalidation and teardown/reclamation.
5. Integrate XEXE loading into process lifecycle, including segment mapping, BSS and relocation validation.
6. Re-run host, RV64 S-Mode/QEMU and full Core workflows on the changed implementation SHA.
7. Keep physical VisionFive 2 boot as a separate hardware validation gate.

## Session integrity
This checkpoint records GitHub branch lookup, prior checkpoint readback, exact-SHA push/PR workflow queries, four workflow run records, job-step results, decoded QEMU job log and source-file inspection performed on 2026-12-14. No kernel source was modified.
