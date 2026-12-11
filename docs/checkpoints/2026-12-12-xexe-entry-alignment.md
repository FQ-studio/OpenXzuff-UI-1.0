# 2026-12-12 — XEXE entry-alignment boundary regression

## Repository state
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `fix/xexe-rv64-entry-alignment`
- Parent branch: `feat/xgo-cross-platform-host-cli` (PR #16)
- Stacked change: PR #36; do not merge this child independently of PR #16.
- Source-test commit: `2da190efb1ede310b5de73b4be594727855f4b09`.

## Code change
Extended `tests/xexe_loader_test.cpp` with a positive boundary case:
- Existing negative fixture rejects entry offset header-size + 1.
- New positive fixture accepts header-size + 2, the next 2-byte-aligned entry within the 4-byte code payload.
- The test also verifies that the validator preserves the interior entry offset in `XexeView`.

This distinguishes the RV64IMAC IALIGN=16 requirement (16 bits / 2 bytes) from an incorrect 4-byte or 16-byte alignment restriction.

## Validation evidence before this commit
The preceding PR head had completed:
- Runtime/Core workflow run [47447830670](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830670), job 145441693109: success; all listed build, compiler, SDK/NDK, packaging, runtime and rendering steps completed.
- Windows host workflow run [47447830668](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830668), job 145441693485: success; compiler, CLI and XEXE tests completed.
- VisionFive 2 host/contract workflow run [47447830654](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830654), job 145441693147: success; host build, strict-warning compilation, registered tests and board-contract checks completed. This is not a physical board boot.

These results predate source commit 2da190e. They do not validate the newly added positive test. Fresh Actions results for commit 2da190e must be inspected before claiming this added test passed.

## Scope boundaries
- XEXE v1 remains a 32-byte-header, code-only image.
- This change is a validator regression test, not a loader implementation.
- Data/BSS segments, relocations, production linker, CRT/startup, general user-process loader and actual `.xexe` execution remain incomplete.
- `xgo run` must continue to report that the general process loader is unavailable.
- No QEMU S-Mode run is claimed for this new test commit.

## Next gates
1. Inspect Actions for exact commit 2da190e and repair any failure.
2. Run focused and full CTest on the updated branch.
3. Add a dedicated kernel/QEMU path that exercises validator acceptance/rejection on the same integrated code.
4. Design XEXE v2 segment and relocation semantics before production linker work.
