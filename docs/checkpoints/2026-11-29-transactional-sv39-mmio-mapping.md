# 2026-11-29 — Transactional sparse Sv39 MMIO mapping

## Scope

Harden the RV64 kernel's sparse MMIO page-table mapper. Previously, the mapper allocated and linked intermediate tables while iterating pages. A later table-pool exhaustion or PTE conflict could therefore return an error after earlier pages and root entries had already been installed.

## Changes

- Add a pure, no-alloc sparse-table reservation planner shared with host tests.
- Validate the existing root/L0 table inventory, rejecting duplicate, malformed, or orphan keys.
- Preflight the complete mapping's root slots, intermediate PTEs, and already-present leaf PTEs before the first page-table write.
- Materialize and link all reserved tables only after preflight succeeds.
- Keep mapping idempotent for an identical existing mapping and allow safe extension into unused leaves of an existing L0 table.
- Keep the bounded pool size at eight root-level and eight level-0 tables.

## Tests added

- Region crossing the 1 GiB Sv39 root boundary reserves both root and L0 tables.
- Existing root/L0 tables are reused without new reservations.
- Root-pool exhaustion is detected before any mutation.
- L0-pool exhaustion is detected before any mutation.
- Duplicate root entries and orphan L0 keys are rejected.

## Validation boundary

The pure reservation planner is host-testable. The actual page-table writes remain privileged RV64 code and require the RV64 OpenSBI/QEMU workflow. No physical-board boot, SMP safety, dynamic MMIO hotplug, or long-duration stability is claimed.
