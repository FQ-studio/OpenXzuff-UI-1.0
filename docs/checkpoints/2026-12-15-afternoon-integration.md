# 2026-12-15 — Afternoon integration and verification checkpoint

## Repository state
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Active kernel work branch: `feat/task-address-space-metadata-switch`
- PR #20: open, Draft, mergeable; base `feat/gravity-ai-gail-arithmetic`; head `668e1f2c891e614df57e604464c02517ab137df4`.
- Previous checkpoint: `docs/checkpoints/2026-12-14-afternoon-verification.md`; fetched and read back before this update.
- Branch inventory confirms separate branches `gravity-abi-v1-implementation`, `gravity-rust-syscall-trap`, `gravity-rust-syscall-trap-main`, `gravity-abi-v1-implementation`, and other kernel/Gravity workstreams. Their presence does not mean they are merged into PR #20 or main.

## Exact-SHA CI evidence
Queried pull_request-event Actions for exact head `668e1f2c891e614df57e604464c02517ab137df4`. Four runs were returned, all completed with conclusion success:
1. RV64 S-Mode Kernel — run `49224797010` (#817), job `151434515605`, `build-and-qemu-boot`.
2. VisionFive 2 Kernel Readiness — run `49224797013` (#694).
3. OpenXzuff UI Runtime, OS Contracts and 3D — run `49224797014` (#897), job `151434515219`.
4. Win32 Gaming Gravity Backend Bridge — run `49224797061` (#404).

The RV64 job's 9 substantive steps all completed successfully: RV64 ecall adapter compile, host allocator tests, kernel ELF build, QEMU virt FDT dump, OpenSBI/QEMU UART RX interrupt smoke, and artifact upload. VisionFive 2 is hosted host/contract readiness only, not physical board boot. Core job's 31 substantive steps completed successfully, including OS contracts/Xzuff Go tests, XEXE fixture, RV64 NDK example, Android ARM64 xgo cross-build/package, Luau, JavaScript, Lua, OpenXzuff3D, render verification and artifact upload. The Gravity bridge run completed successfully.

## QEMU log inspected for run 49224797010
Fetched decoded job log for job `151434515605`. Actual serial output includes:
- OpenSBI v1.3 and `RV64 S-mode entry: OK`.
- FDT UART ancestor-ranges translation, UART and PLIC identity supervisor-only non-executable MMIO mappings.
- PLIC S-mode context: hart 0, context 1, cause 9; UART route source a.
- UART 16550 loopback PASS; PLIC MMIO access and external interrupt dispatcher PASS.
- UART PLIC RX burst PASS with four bytes `5a,6b,7c,8d`.
- Sv39 bootstrap distinct kernel/user roots, W^X sections, per-task supervisor trap stacks.
- Physical page allocator and kernel heap alloc/free smoke PASS.
- S-mode trap save/restore, cooperative scheduler, timer preemption and callee-saved/private-stack preservation PASS.
- U-mode Exit/Yield, unknown syscall -ENOSYS, IPC empty receive -EAGAIN and mailbox round-trip, Sv39 map/protect/unmap and W^X rejection, supervisor trap-stack switch, VFS ownership and process-exit handle cleanup PASS.
The workflow's shell explicitly greps for the expected serial assertions. QEMU is bounded CI smoke, not long-duration stability or physical-board validation.

## Morning ABI audit — integration blocker found
Fetched current `main` SDK headers:
- `sdk/gravity/sysroot/usr/include/gravity/abi.h`
- `sdk/gravity/sysroot/usr/include/gravity/syscall.h`

The C SDK ABI currently defines syscall IDs 0..4 (EXIT, SEND_MESSAGE, RECEIVE_MESSAGE, MAP_MEMORY, YIELD), with RV64 `ecall` wrappers using a7 and arguments in a0/a1. Wrappers are present for Exit, Yield, SendMessage and ReceiveMessage; no MapMemory wrapper was found. The C header documents errno-style negative results.

Fetched `kernel/src/abi.rs` from separate branch `gravity-abi-v1-implementation`. It defines a different syscall namespace: ABI_INFO=0, TASK_OPEN=0x0100, TASK_EXIT=0x0101, TASK_YIELD=0x0102, MEM_ALLOC=0x0200, MEM_MAP=0x0201, MEM_UNMAP=0x0202, IPC=0x0300..., plus framebuffer/input/clock/capability ranges. It also defines ABI structures, Sv39 user-range validation, W^X memory-flag validation and capability-right validation.

**Critical finding:** the C SDK ABI v1 syscall numbering (0..4) and the separate Rust ABI branch numbering (0x0000/0x0100/0x0200/...) are incompatible. Do not copy or merge one side into the other until a single normative ABI is selected and the kernel dispatcher, trap path, C headers, SDK examples, and tests are migrated together. This is an ABI integration blocker, not a build failure. The separate Rust ABI branch has not been shown to be merged into main or PR #20. The earlier audit also found no Linux Backend or Bionic Minimal implementation in the repository; no such component was integrated.

## VM source boundary
Fetched `kernel/src/vm.rs` from `feat/task-address-space-metadata-switch`. It still declares static bootstrap `KERNEL_ROOT` / `USER_ROOT` and static level tables. `switch_to_root` accepts only those bootstrap-provisioned roots; arbitrary process-owned roots are rejected. User heap mapping remains bounded to the built-in arena/window. Therefore dynamic independent per-process page-table allocation, ownership/reclamation and complete multi-process SATP lifecycle are not established.

## Validation boundaries
- Exact-SHA PR-event CI succeeded for all four workflows on `668e1f2`.
- QEMU serial output was fetched and inspected; artifact ZIP was not independently downloaded/unpacked.
- No local build was run in this environment; CI supplied build/test evidence.
- No kernel source implementation was changed in this session. No source fix was warranted without a failing test, and ABI numbering must be resolved before cross-branch integration.
- No physical VisionFive 2 boot, long-duration stability, or full product completion is claimed.

## Next engineering gates
1. Resolve and document one canonical Gravity ABI v1 syscall-number/register/errno contract before merging SDK and Rust ABI branches.
2. Add the missing SDK MapMemory wrapper only after its exact syscall semantics and number are normative; implement/validate the matching kernel service rather than exposing a wrapper that returns unsupported.
3. Integrate syscall dispatcher and RV64 trap frame against the canonical ABI; test unknown calls and every supported syscall through U-mode ecall.
4. Implement physical-page ownership and dynamic independent Sv39 roots, then SATP switching, TLB invalidation and teardown/reclamation.
5. Re-run host tests, RV64 ELF cross-build, OpenSBI/QEMU and full Core workflows on the changed source SHA.
6. Keep physical VisionFive 2 boot as a separate hardware gate.

## Session integrity
This checkpoint records repository branch/PR lookup, prior checkpoint readback, exact-SHA workflow runs, job-step metadata, decoded QEMU job log, current main SDK header reads and separate Rust ABI branch source inspection on 2026-12-15. It does not claim a continuous three-hour session or unobserved test results.
