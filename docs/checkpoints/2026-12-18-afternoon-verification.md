# 2026-12-18 — Afternoon integration and verification checkpoint

## Repository baseline
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Branch: feat/task-address-space-metadata-switch
- Source checkpoint: c516f117c5c81d02711558356a5e28dbf0ef0c23
- Previous checkpoint file fetched from this branch: docs/checkpoints/2026-12-17-afternoon-verification.md
- No implementation changes were made during this session. This checkpoint records CI evidence and source audit only.

## Exact-SHA GitHub Actions
Pull-request event for c516f117c5c81d02711558356a5e28dbf0ef0c23 returned four completed SUCCESS runs:
1. Win32 Gaming Gravity Backend Bridge #407 — run 49989898968.
2. RV64 S-Mode Kernel #820 — run 49989899209.
3. VisionFive 2 Kernel Readiness #697 — run 49989898949.
4. OpenXzuff UI Runtime, OS Contracts and 3D #900 — run 49989898941.
Push-event query returned no runs.

## Job-level evidence
- RV64 job build-and-qemu-boot: job 154090749438, SUCCESS.
- VisionFive 2 readiness host job: 154090749081, SUCCESS. This is host/contract readiness, not physical board boot.
- OpenXzuff Core build job: 154090749020, SUCCESS. Steps include OS contract tests, Xzuff Go compiler tests and XEXE fixture, RV64 bare-metal NDK example, Android ARM64 xgo cross-compile, Luau source/package smoke tests, JavaScript and Lua host tests, OpenXzuff3D geometry/transforms/render tests and render-image verification.
- Gravity bridge host mock job: 154090748962, SUCCESS.
- Gravity RV64 U-mode adapter cross-compile job: 154090749367, SUCCESS.

## Decoded RV64 QEMU log
Fetched job log for job 154090749438. Observed:
- OpenSBI v1.3; RV64 S-mode entry OK.
- QEMU virt FDT UART and PLIC discovery, context and route assertions PASS.
- UART loopback PASS.
- PLIC external interrupt dispatcher PASS.
- UART PLIC RX IRQ burst PASS: source=a, count=4, bytes=5a,6b,7c,8d.
- Sv39 bootstrap isolation, distinct kernel/user roots and W^X assertions PASS.
- 16 supervisor-only per-task trap-stack slots assertion PASS.
- Physical allocator manages 0x3efc pages under 64 MiB RAM budget; alloc/free smoke PASS.
- Kernel heap 65536-byte arena; alloc/free smoke PASS.
- S-mode trap round-trip and cooperative scheduler state test PASS.
- RV64 timer preemption with 3 interrupts PASS.
- U-mode trap-stack switch/user SP preservation PASS.
- U-mode timer preemption/saved-frame resume PASS.
- Unknown syscall -ENOSYS PASS.
- Callee-saved register/private stack preservation PASS.
- IPC empty receive -EAGAIN and mailbox round-trip PASS.
- U-mode Sv39 map/protect/unmap and W^X rejection PASS.
- U-mode Yield context switch and Sv39 isolation PASS.
- Process-owned VFS handle isolation PASS.
- Process exit handle cleanup PASS: remaining=0.
- U-mode Exit syscall + scheduler task exit PASS.
- Release compilation emitted 23 dead-code warnings; no compile failure.

## Source audit: U-mode breakpoint diagnostic remains weak
Fetched current branch files:
- kernel/src/umode_trap.S (blob 19ca1f2328891f553d1128aa0435268af75b85a6)
- kernel/src/trap.rs (blob c92dcc58d8b6ae2e2540fe759af95faa37c23120)

Assembly probe ends with EXIT ecall then ebreak; the separate .Lumode_probe_failed label also executes ebreak. In trap.rs, scause=3 currently emits the same generic message and halts, without printing sepc/stval or identifying which assertion failed. Thus a future recurrence still cannot be localized from this handler. The current successful run does not explain the earlier 16 Dec failure.

Recommended safe diagnostic change, not applied:
- Replace probe assertion branches with a small failure-ID macro/sequence that stores a unique ID in a0 before ebreak.
- Use a distinct post-EXIT sentinel path.
- In scause=3 handler print a0 failure ID plus sepc and stval, while preserving halt behavior.
- Add assembly/host-side contract checks that all failure IDs are unique and that post-EXIT sentinel is not reported as assertion failure.
- Then repeat QEMU several times on unchanged source before attributing root cause.

## ABI and VM status
- Five base syscall IDs remain consistent with prior audit: EXIT=0, SEND=1, RECEIVE=2, MAP=3, YIELD=4.
- Kernel extension IDs 7..12 remain in kernel dispatcher; complete normative public C/Rust header and errno/register contract still needs verification.
- VM source remains bootstrap-root based. The successful log proves bootstrap distinct roots, mappings, allocator smoke and user map/protect/unmap operations; it does not prove dynamic per-process root allocation, page-table ownership or full reclamation.
- No physical VisionFive 2 boot evidence.

## Execution boundary
No source implementation was modified. No local host build, local RV64 cross-build or local QEMU was available in this run. The evidence above is from exact-SHA GitHub Actions and decoded job log. Do not claim stability, physical-board boot, or complete dynamic address-space lifecycle.

## Next actions
1. Instrument U-mode assertion failures with unique IDs and separate post-EXIT sentinel.
2. Repeat QEMU on unchanged source to check reproducibility.
3. Add focused regression tests for syscall ABI and process exit cleanup.
4. Publish normative syscall IDs 0..12, errno and register semantics.
5. Continue physical-page ownership and dynamic Sv39 only after diagnostic coverage improves.
