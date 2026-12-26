# 2026-12-27 Morning: allocator ownership migration audit

## Verified source revision

- Branch: `feat/task-address-space-metadata-switch`
- Audited source HEAD: `1bff027eef556486b463c15ce85e4138aa984353`
- PR: #20, open and draft; base `feat/gravity-ai-gail-arithmetic`.
- This note is an audit checkpoint only. It does not claim that ownership metadata or dynamic Sv39 has been implemented.

## CI evidence at the audited HEAD

The pull-request event has four completed successful workflow runs:

- RV64 S-Mode Kernel #835: `51741682940`
- VisionFive 2 Kernel Readiness #716: `51741682933`
- Win32 Gaming Gravity Backend Bridge #419: `51741682952`
- OpenXzuff UI Runtime, OS Contracts and 3D #919: `51741682930`

RV64 job `build-and-qemu-boot` completed all listed steps, including host allocator tests, RV64 ELF build, QEMU FDT inspection, OpenSBI/QEMU UART RX injection, and artifact upload. Artifact:
- `openxzuff-gravity-kernel-rv64-s-mode`
- ID `17830768492`
- Size 99,813 bytes
- SHA-256 `c393b3c0034f9d3084a6242099284b5de23cb04b955a456fd2cedd9a8c1dfabf`

The workflow job result is available; this audit did not retrieve the artifact's archived serial-log contents. No physical VisionFive 2 boot is established by these checks.

## Source findings

### Physical allocator

`kernel/src/page_alloc.rs` still uses:
- `free_stack: [usize; 16384]`
- `ledger: [usize; 16384]`
- allocation state inferred from ledger membership minus free-stack membership.
- `alloc()`, `alloc_in_range()`, `free(addr)`, and `is_allocated(addr)`.

There is no per-page owner, page kind, explicit state, or reference count. The fixed pool ceiling remains 16,384 × 4 KiB = 64 MiB.

The transactional reinitialization regression test remains in `kernel/allocator-tests/tests/page_allocator_reinit.rs`.

### Exact migration call sites found

1. `kernel/src/main.rs`: early allocator smoke path calls `alloc()` and `free(page)`. This should migrate to an explicit Kernel owner / Data kind contract or remain a clearly isolated bootstrap-only test.
2. `kernel/src/vm.rs`: user heap mapping calls `alloc_in_range()`; rollback branches release pages with `free(old_page)` and `free(physical)`.
3. `kernel/src/vm.rs`: user heap unmap validates with `is_allocated()`, then releases each frame with `free(physical)`.
4. `kernel/src/runtime.rs`: the user unmap syscall path delegates to `vm::unmap_user_memory`.

The VM rollback paths are especially important: every allocated frame must be released with the same owner/kind token on every failure branch. The unmap path must validate all pages before mutating PTEs, invalidate translations before frames become reusable, and not use a generic unrestricted free for process-owned frames.

### VM architecture boundary

`kernel/src/vm.rs` still declares static bootstrap roots and static intermediate tables, including MMIO table pools. The current process metadata stores a supplied root address, but it does not dynamically construct an independently owned Sv39 hierarchy. The existing metadata tests explicitly leave physical ownership to the caller.

## Phase A implementation contract

The next code change should be staged rather than introducing a superficial owner field:

1. Add a fixed-capacity metadata slot per managed physical page, initialized transactionally with the inventory.
2. Define explicit owner identity (Kernel, Process(pid), Shared(id)), page kind (Data, PageTable(level)), and state (Free, Allocated, Quarantined).
3. Use checked reference-count operations; reject owner/kind mismatch, double release, overflow and underflow.
4. Add an owned allocation API, including range-constrained allocation, and a checked release API requiring the matching owner and kind.
5. Migrate every call site listed above, including every VM rollback branch, before making legacy `free(addr)` unavailable to process-managed frames.
6. Preserve failed-reinitialization semantics and add tests for ownership mismatch, wrong kind, duplicate release, reference-count boundaries, range constraints, exhaustion and rollback.

Do not classify the current static bootstrap page-table objects as allocator-owned pages unless they are first moved into the allocator's managed physical inventory. Their lifetime and MMIO sharing policy need a separate explicit contract.

## Not implemented / not claimed

- Per-page ownership metadata and reference counting.
- Allocator-backed page-table allocation.
- Dynamic independent Sv39 roots.
- Process address-space teardown and reclamation.
- SMP TLB shootdown.
- Physical VisionFive 2 boot.

This checkpoint records the verified starting point and concrete migration surface for Phase A.