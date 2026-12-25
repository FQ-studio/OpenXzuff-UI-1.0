# 2026-12-23 — Afternoon integration and verification checkpoint

## Repository snapshot
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Branch: `feat/task-address-space-metadata-switch`
- Verified branch HEAD before this checkpoint: `d069d0b235a8f73aae9d810f857de98db795307e`
- Previous checkpoint: `docs/checkpoints/2026-12-22-afternoon-verification.md`
- PR #20: open, draft, not merged; current GitHub API reports `mergeable: true`.
- PR head SHA exactly matches branch HEAD. Base: `feat/gravity-ai-gail-arithmetic`.
- No implementation source changes were made in this verification pass.

## Fresh exact-SHA GitHub Actions
Fetched pull_request-event workflow runs for exact SHA `d069d0b235a8f73aae9d810f857de98db795307e` on 2026-12-23. All four runs completed successfully:
1. RV64 S-Mode Kernel — run `50993340065`, job `157428838885`, `build-and-qemu-boot`: SUCCESS.
2. VisionFive 2 Kernel Readiness — run `50993340102`, job `157428839072`: SUCCESS.
3. Win32 Gaming Gravity Backend Bridge — run `50993340168`: both host bridge job `157428839851` and RV64 adapter job `157428839848` SUCCESS.
4. OpenXzuff UI Runtime, OS Contracts and 3D — run `50993340029`, job `157428839658`: SUCCESS.

No push-event runs were returned for this SHA.

## Host allocator tests and RV64 release build
Decoded RV64 job log:
- `kernel/allocator-tests` library suite: 159 passed, 0 failed.
- Address-space metadata integration suite: 3 passed, 0 failed.
- Page allocator reinitialization integration suite: 1 passed, 0 failed.
- Doc tests: 0 tests.
- Total executed non-doc tests: 163 passed, 0 failed.
- RV64 kernel release profile completed successfully in 4.80 seconds.
- Kernel build emitted 23 non-fatal dead-code warnings.

## QEMU serial evidence
Decoded job log for job `157428838885` contains actual serial output and matching required-marker checks:
- OpenSBI v1.3; `RV64 S-mode entry: OK`.
- FDT UART and PLIC discovery; S-mode context and UART route PASS.
- UART and PLIC identity MMIO mappings are supervisor-only and non-executable.
- UART 16550 loopback PASS.
- UART PLIC RX burst PASS: four bytes `5a,6b,7c,8d`.
- Sv39 bootstrap roots distinct; U-mode mappings isolated.
- Kernel W^X: text RX, rodata R, data RW.
- Per-task supervisor trap stacks: 16 slots.
- Physical page allocator and heap alloc/free smoke tests PASS.
- S-mode trap save/restore, cooperative scheduler, timer preemption and callee-saved/private-stack preservation PASS.
- IPC empty receive EAGAIN and mailbox round-trip PASS.
- U-mode map/protect/unmap, W^X rejection, Yield/isolation, timer resume and unknown syscall ENOSYS PASS.
- Process-owned VFS handle isolation PASS; exit cleanup remaining=0.
- U-mode Exit syscall and scheduler task exit PASS.

Artifact:
- Name: `openxzuff-gravity-kernel-rv64-s-mode`
- ID: `17519767560`
- Size: 99,815 bytes
- ZIP SHA-256: `8077a48b9f57dedc606865e1045cce6122b935753e47ca0f634b0db5e9f3232a`
- URL: https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/50993340065/artifacts/17519767560

## VisionFive 2 and Core evidence
VisionFive 2 job:
- Root CTest: 19/19 passed, 0 failed.
- Tests include OS smoke, Xzuff Go compiler/CLI checks, XEXE validation, SBI wrapper, syscall dispatch, RV64 trap frame, Win32 bridge, RV64 user trap dispatch and Gravity AI contract tests.
- This is host/contract readiness only, not physical VisionFive 2 boot.

OpenXzuff Core job:
- OS contracts, Xzuff Go compiler and XEXE fixture steps succeeded.
- Gravity RV64 NDK example and Android ARM64 Xzuff Go/xgo build and packaging succeeded.
- Gravity RV64 SDK/NDK packaging succeeded.
- Luau build, source smoke and package smoke succeeded.
- JavaScript CTest: 2/2 passed.
- Lua CTest: 2/2 passed.
- OpenXzuff3D CTest: 1/1 passed.
- Render smoke and rendered-image verification steps succeeded.
- Non-fatal vendored Luau Unicode bidi warnings (U+200E), unused-parameter warnings, and Node.js punycode/url.parse deprecation warnings were observed.

Gravity backend:
- Host bridge CTest: 2/2 passed.
- RV64 U-mode ecall adapter cross-compilation succeeded.

## Source audit — ownership and VM boundary
Fetched current branch files:
- `kernel/src/page_alloc.rs`
- `kernel/src/vm.rs`
- `kernel/allocator-tests/src/lib.rs`
- `docs/design/rv64-physical-page-ownership-and-dynamic-sv39.md`

Observed current allocator:
- Fixed capacity 16,384 pages, 4 KiB each (64 MiB).
- `free_stack` stores available addresses; `ledger` stores managed addresses.
- Allocation state is inferred by membership.
- `free(addr)` checks alignment, managed membership and double-free.
- No explicit Process/Kernel/Shared owner, page kind, or reference count.

Observed current VM:
- Static `KERNEL_ROOT` and `USER_ROOT`, plus static intermediate page tables.
- Bootstrap mappings and bounded built-in user heap remain the current implementation.
- No allocator-backed independent per-process root lifecycle, page-table reclamation, or SMP TLB shootdown is established by this source.
- Existing QEMU isolation checks validate the two bootstrap roots, not arbitrary dynamic roots.

The design document remains explicitly design-only. No ownership or Dynamic Sv39 implementation is claimed.

## Diagnosis and actions
- All four exact-SHA workflows passed; no failing test was found to justify a speculative source patch.
- No source implementation change was made.
- The prior report of PR mergeability false is superseded by the current API response: PR #20 now reports mergeable true, while remaining open and draft.
- No merge was performed.
- No local build was run; CI logs are the build/test evidence.

## Next engineering gates
1. Implement explicit per-page state, owner, kind and checked reference-count metadata while preserving transactional initialization.
2. Add wrong-owner, wrong-kind, double-release, refcount and exhaustion regression tests.
3. Add allocator-backed page-table allocation and transactional address-space creation.
4. Register live roots before SATP switching; validate lifecycle and ownership, not only alignment/PPN encoding.
5. Add independent dynamic Sv39 roots, mapping isolation, teardown and TLB invalidation tests.
6. Keep SMP shootdown and physical VisionFive 2 boot as separate unverified gates.

## Session integrity
This checkpoint records exact-SHA GitHub Actions runs, decoded job logs, source files and artifact metadata inspected on 2026-12-23. It does not claim a continuous three-hour execution, local build, physical-board boot, SMP validation, or completed Dynamic Sv39.
