# 2026-11-30 — Sv39 upper-boundary and sparse-inventory regressions

## Repository state

- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Development branch: `feat/gravity-ai-gail-arithmetic`
- Code commit under test: `e30532e51441f29dae4dc233574c86da2115654d`
- Pull request: #18 (open; no merge performed)
- Default branch `main` was not modified.

## Changes

Added four host regression tests to `kernel/src/mmio_map.rs`:

1. Accept the final 4 KiB page of the lower canonical Sv39 window (root index 255, level-1 index 131071), reserve its tables, and reject ranges extending beyond the window.
2. Reject forged `MmioMapPlan` values with inconsistent root index, level-1 indexes, page count, table count, or end address.
3. Reject malformed inventory entries: root index outside 0..255, duplicate level-0 keys, out-of-range level-1 index, and partial empty-key sentinel.
4. Reuse a fully occupied eight-entry level-0 table pool when all eight tables already cover the requested 16 MiB range.

The tests exercise the pure reservation planner. They do not claim to simulate privileged PTE writes or hardware MMIO behavior.

## Validation

Both RV64 S-Mode workflow events ran against the exact code commit above:

- Push run #46322545172 — success.
- Pull-request run #46322548657 — success.
- Rust host tests: 150 passed, 0 failed.
- RV64 adapter cross-compile and kernel ELF build: successful.
- OpenSBI/QEMU smoke: successful.
- QEMU serial assertions included FDT/PLIC discovery, supervisor-only NX MMIO mappings, UART loopback, four-byte UART RX PLIC burst, timer preemption/context switching, IPC mailbox round-trip, Sv39 map/protect/unmap and process-exit handle cleanup.
- Artifact: [RV64 S-Mode build and QEMU logs](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46322545172/artifacts/15334034475).

VisionFive 2 host readiness run #46322545213 passed 16/16 CTest checks. This is not a physical-board boot result.

The OpenXzuff Runtime/Core workflow for this commit was still in progress at the time of this checkpoint; no overall Core PASS is claimed.

## Remaining boundaries

- The sparse MMIO pools remain bounded to eight root-level and eight level-0 tables.
- The MMIO mapper is still single-hart; no SMP serialization or concurrent mapping guarantee is claimed.
- The QEMU run validates the current OpenSBI/QEMU configuration only.
- Physical VisionFive 2 boot and hardware interrupt delivery remain unverified.
