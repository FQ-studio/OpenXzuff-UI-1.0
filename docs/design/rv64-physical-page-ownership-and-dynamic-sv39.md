# RV64 Physical Page Ownership and Dynamic Sv39 Design

Status: design checkpoint only. This document records the next implementation contract after inspecting the current branch. It does not claim that ownership metadata, dynamic roots, reclamation, or multi-process VM are implemented.

Inspected branch: `feat/task-address-space-metadata-switch`  
Inspected checkpoint: `0cacf7c11bb62db9713f9319b6a0abab5f75f93d`

## 1. Current implementation boundary

- `PageAllocator` has a fixed inventory of at most 16,384 4 KiB pages (64 MiB).
- The allocator's `ledger` records managed physical addresses; `free_stack` records currently free addresses. Allocation state is inferred from membership in those arrays.
- `alloc_in_range` restricts allocation to the current kernel identity-mapped window.
- `free(addr)` validates alignment, managed membership, and double-free, but does not validate a process owner or page role.
- `vm.rs` constructs static bootstrap `KERNEL_ROOT` and `USER_ROOT` page tables and static intermediate tables. `switch_to_root` accepts only those two provisioned roots.
- User heap mapping allocates data pages, but the current runtime is still bounded to the built-in user address space.
- MMIO sparse page-table storage is a separate fixed static pool and is linked into both bootstrap roots.

## 2. Ownership model required before dynamic roots

Replace implicit free/allocated membership with explicit metadata for every managed page. The implementation should remain allocation-free during early boot and preserve the fixed-capacity limit initially.

Required conceptual fields:

- physical page address;
- state: Free, Allocated, or Quarantined;
- owner: Kernel, Process(ProcessId), or Shared(ShareId);
- kind: Data, PageTable(level), KernelImage/Boot, or other explicitly approved role;
- reference count for explicitly shared allocations.

Reserved firmware/FDT/MMIO ranges must remain outside the allocatable inventory. A page may enter Free only after its mapping and ownership references have been removed. Unknown owner, wrong kind, refcount underflow/overflow, duplicate release, and release of a still-linked page table must be rejected.

### API direction

Introduce checked operations rather than silently changing the meaning of existing callers:

- allocate a page for a specified owner and kind;
- retain/release a shared page through checked reference-count operations;
- free an exclusively owned page only when owner and kind match;
- query metadata for diagnostics and tests.

Keep a narrow compatibility wrapper only while all call sites are migrated. Do not let a generic `free(addr)` release process-owned or page-table pages without an ownership token.

## 3. Dynamic Sv39 address-space contract

An address-space object should own:

- a unique, page-aligned root physical address encodable in Sv39 SATP (44-bit PPN);
- an address-space/process identifier and lifecycle state;
- the set or discoverable tree of private intermediate page tables;
- user leaf mappings and their page ownership;
- references to shared supervisor-only mappings.

Creation must be transactional: reserve all required pages and validate all PTE plans before publishing the address-space object or switching SATP. On failure, release only pages acquired by that transaction and leave existing roots and mappings unchanged.

The root must not be accepted by SATP switching merely because it is aligned and encodable. It must be registered as a live address-space root and pass ownership/lifecycle validation.

## 4. Kernel mapping strategy

Do not blindly copy all bootstrap PTEs and then mutate shared tables.

- Preserve supervisor-only kernel mappings in every process root.
- Treat shared lower-level page-table subtrees as immutable while referenced by multiple roots, or copy the relevant intermediate table before adding process-private entries.
- Keep user mappings out of shared supervisor-only subtrees.
- Keep device/MMIO mappings supervisor-only (U=0), with a documented synchronization path when a new device mapping is added.
- Define ownership and reference-count rules for shared page-table pages separately from process-private page-table pages.

The current static MMIO table pool is not automatically owned by the proposed allocator. Migration of that pool must be a separate, tested change.

## 5. Teardown and TLB ordering

A process exit must not immediately free its root or leaf pages.

Required ordering for a future teardown path:

1. Mark the address space Dying and prevent new mappings or references.
2. Ensure it is no longer the active SATP root on any participating hart.
3. Invalidate relevant translations with `sfence.vma` (and use a remote shootdown protocol before SMP is enabled).
4. Walk only registered private page-table pages; validate each PTE and ownership record.
5. Release process-owned leaf pages and private intermediate tables exactly once.
6. Drop references to shared mappings; free a shared page only when its reference count reaches zero.
7. Release the root page last and mark the address space Dead.

The present QEMU configuration exercises one HART. This design must not imply SMP-safe TLB shootdown until a multi-HART protocol is implemented and tested.

## 6. Implementation sequence and acceptance tests

### Phase A — allocator metadata
- Add explicit per-page state, owner, kind, and checked reference count.
- Preserve transactional initialization semantics.
- Test exhaustion, invalid owner, wrong-kind free, double free, refcount overflow/underflow, and failed initialization preserving the live pool.

### Phase B — allocator-backed page-table primitives
- Allocate and zero one page-table page with PageTable(level) ownership.
- Validate page alignment and SATP PPN width.
- Add checked PTE encode/decode and table-child ownership checks.
- Test rollback when any intermediate allocation fails.

### Phase C — dynamic root and mappings
- Create/destroy an inactive address space without switching SATP.
- Copy or share supervisor mappings according to the explicit sharing policy.
- Map/unmap user pages and protect permissions with W^X checks.
- Test isolation between at least two independent roots.

### Phase D — scheduler integration
- Store a registered address-space handle in each process record.
- Switch SATP only to a live registered root.
- Test schedule, yield, block, wake, exit, and root retention across transitions.

### Phase E — reclamation and hardware validation
- Add single-HART TLB invalidation and teardown tests first.
- Add QEMU tests for two U-mode address spaces with distinct mappings.
- Only later add multi-HART shootdown and physical VisionFive 2 validation.

## 7. Non-goals for this checkpoint

This document does not implement:
- physical-page ownership or reference counting;
- dynamic page-table allocation or independent process roots;
- general multi-process U-mode execution;
- TLB shootdown across HARTs;
- physical-board boot validation.

Each phase must land as a separate, reviewable change with host tests, RV64 ELF build, and OpenSBI/QEMU evidence where applicable.
