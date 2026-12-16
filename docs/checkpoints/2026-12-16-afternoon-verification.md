# 2026-12-16 — Afternoon integration and verification checkpoint

## Repository state
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Active branch: `feat/task-address-space-metadata-switch`
- Head: `cfdc92a8251b6a65edebb8ce5f9eb394c3528ddb`
- Parent: `668e1f2c891e614df57e604464c02517ab137df4`
- Latest commit is documentation-only: `docs: record 2026-12-15 afternoon integration checkpoint`.
- PR #20 is open, Draft, not merged, mergeable; base `feat/gravity-ai-gail-arithmetic`. It is not based directly on main.
- Compare API confirms exactly one commit ahead of 668e1f2 and no source-file changes in that commit.

## Exact-SHA GitHub Actions
For head `cfdc92a8251b6a65edebb8ce5f9eb394c3528ddb` (pull_request event):
1. Win32 Gaming Gravity Backend Bridge #405, run `49482005808`: SUCCESS.
2. VisionFive 2 Kernel Readiness #695, run `49482005883`: SUCCESS (host/contract checks only; not physical board boot).
3. OpenXzuff UI Runtime, OS Contracts and 3D #898, run `49482005898`: SUCCESS.
4. RV64 S-Mode Kernel #818, run `49482005771`: FAILURE on attempt 1.

The RV64 job completed:
- RV64 ecall adapter compile: success.
- Host allocator tests: success.
- Kernel ELF build: success.
- QEMU FDT dump: success.
- OpenSBI/QEMU UART + kernel smoke: failure.
- Artifact upload: success.

## RV64/QEMU failure diagnosis
Fetched decoded job log for job `152327527949`.
QEMU reached OpenSBI v1.3 and RV64 S-mode entry. FDT UART/PLIC discovery, MMIO mappings, UART loopback, PLIC dispatcher, UART RX IRQ burst (bytes 5a,6b,7c,8d), Sv39 bootstrap isolation/W^X, allocator, S-mode trap, scheduler/timer preemption, U-mode timer resume and unknown-syscall -ENOSYS assertions appeared in serial output.

The test then emitted:
`Unexpected U-mode breakpoint before Exit syscall`
The harness consequently reported:
`QEMU UART test failed: interrupt round-trip or final kernel runtime smoke marker missing.`

This is not an UART failure: the UART RX burst PASS marker was present. The final U-mode probe did not reach the expected Exit syscall completion/cleanup markers. The U-mode assembly has an explicit `.Lumode_probe_failed: ebreak` path as well as an `ebreak` immediately after Exit ecall. The current trap handler reports both as the same generic unexpected U-mode breakpoint, so the exact failing syscall/assertion is not yet identified. Do not label the failure transient or assign a specific failing syscall without more evidence.

The failed run's artifact upload succeeded:
- Artifact ID: `16850533697`
- ZIP size: 99,302 bytes
- ZIP SHA-256: `9d41658374c46beda18687b018b43fecd659d86db435df1cad3598da3ca820c3`
- Artifact contains kernel ELF/bin, serial log and QEMU DTB/DTS according to upload log.

A retry of the failed job was requested via GitHub Actions. Attempt 2 was queued/in progress at the time of checkpoint creation; no retry result is claimed here.

## ABI and VM audit
- Current kernel branch has `kernel/src/syscall_abi.rs` defining public C-compatible syscall numbers: EXIT=0, SEND_MESSAGE=1, RECEIVE_MESSAGE=2, MAP_MEMORY=3, YIELD=4, UNMAP_MEMORY=7, PROTECT_MEMORY=8, OPEN=9, READ=10, WRITE=11, CLOSE=12; errno values include EAGAIN=-11, EFAULT=-14, ENOMEM=-12, ENOSYS=-38, EINVAL=-22.
- Current C SDK header on main (`sdk/gravity/sysroot/usr/include/gravity/abi.h`) defines IDs 0..4 for EXIT/SEND/RECEIVE/MAP/YIELD. The current kernel syscall_abi.rs is consistent for those first five IDs; additional calls 7..12 are kernel extensions and need public contract/header coverage.
- A separate branch `gravity-abi-v1-implementation` has a distinct typed syscall namespace (ABI_INFO/TASK/MEM/IPC ranges). It is separate and must not be merged as-is into the current C-compatible dispatcher. The prior checkpoint's ABI blocker remains a cross-branch contract/documentation issue, but the current kernel branch already has a syscall_abi module using the C IDs for its implemented calls.
- `kernel/src/vm.rs` still uses static bootstrap KERNEL_ROOT/USER_ROOT and static page-table levels; this does not establish dynamic per-process root allocation/ownership/reclamation.
- No source-code changes were made in this session. No local build/QEMU was available in this execution environment.

## Required next actions
1. Inspect the U-mode probe's failed branch with more granular failure codes/serial markers (or inspect the captured serial artifact) to identify which assertion before Exit fails. Preserve the already-passing UART assertions.
2. Check the result of RV64 run #818 attempt 2; a retry alone does not prove a fix.
3. Add targeted regression tests for the exact failing U-mode syscall path once identified; do not mask the ebreak.
4. Publish all syscall IDs 0..12 and errno/register semantics in one normative C/Rust ABI document/header, reconciling the separate typed ABI branch deliberately.
5. Continue physical-page ownership and dynamic Sv39 roots only after syscall/exit regression is green.
6. Re-run host, RV64 cross-build, QEMU and Core workflows on the changed source SHA.
7. Keep physical VisionFive 2 boot as a separate hardware gate.

## Evidence boundary
This checkpoint distinguishes exact-SHA CI results from prior runs. Three workflows succeeded and the RV64 workflow failed on attempt 1. The retry was requested but not yet observed complete. QEMU log shows substantial kernel smoke assertions passing before the U-mode probe breakpoint. No claim of full kernel PASS, stability, physical board boot or product completion is made.
