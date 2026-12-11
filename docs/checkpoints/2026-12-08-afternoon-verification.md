# 2026-12-08 — Afternoon repository and CI verification

## Repository snapshot
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Default branch: main
- Latest commit returned by repository commit listing: 1ca1a7536e4f29ed6ec0aaa4d7d94b616874317c (2026-12-04, Add GNB1 v2 architecture cross-check).
- Work branch: fix/xexe-rv64-entry-alignment
- PR #36 head inspected: f3c6236a40749a63dce58bab9229b02729d59dc0
- PR #36 is OPEN, DRAFT, mergeable, and based on feat/xgo-cross-platform-host-cli (PR #16). Do not merge this child independently of its base.
- PR #20 remains OPEN/DRAFT. It selects between two pre-provisioned Sv39 roots; it does not implement dynamic independent per-process page tables.

## Fresh Actions evidence on exact PR #36 head
GitHub API returned three completed successful pull_request runs:

1. Runtime/Core/OS Contracts/3D — run 47761312451, job 146436169913, SUCCESS. All 31 steps succeeded: OS contract and Xzuff Go configure/build/tests; compiler-generated XEXE fixture; RV64 bare-metal toolchain install; Gravity RV64 NDK configure/build; Android SDK/NDK setup; Android ARM64 xgo cross-compile and packaging; Gravity RV64 SDK/NDK packaging; Luau configure/build/source/package smoke; JavaScript configure/build/test; standard Lua configure/build/test; OpenXzuff3D configure/build/test; scene rendering; rendered-image verification; artifact upload.
URL: https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47761312451

2. VisionFive 2 Kernel Readiness — run 47761312550, job 146436170361, SUCCESS. All nine steps succeeded: checkout, tool installation, OS contract/smoke binary build, strict-warning compile, registered host tests, documented RV64 boot-contract and board-readiness checks.
URL: https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47761312550
Scope: hosted host/contract validation only. This is not a physical VisionFive 2 boot and does not establish QEMU S-Mode execution.

3. Xzuff Go Windows Host Smoke — run 47761312454, job 146436169785, SUCCESS. All seven steps succeeded: configure, build host tools and XEXE validator, compiler/CLI/XEXE tests.
URL: https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47761312454

## Source change reviewed
PR #36 changes Kernel/include/openxzuff/kernel/xexe_loader.hpp, Kernel/src/xexe_loader.cpp, tests/xexe_loader_test.cpp and checkpoint documentation.
It adds XexeValidationError::MisalignedEntry and rejects odd RV64IMAC entry offsets (IALIGN=16 means 16-bit / 2-byte alignment). The negative fixture uses header-size + 1. The valid compiler-generated entry at offset 32 remains accepted. A prior intermediate strict-warning failure from an unhandled enum switch was addressed; all three fresh exact-head workflows above pass.

## Explicit verification boundaries
- The Runtime/Core workflow builds the RV64 NDK example; this is not a Gravity Kernel S-Mode ELF build.
- The VisionFive 2 workflow performs host/contract checks; it is not a physical board boot or QEMU run.
- No fresh RV64 Kernel ELF + OpenSBI + QEMU run was found for this exact PR head.
- XEXE v1 remains code-only. This change does not implement general process loading, segment mapping, data/BSS, relocations, linker, CRT or runtime startup. xgo run must continue to report that a general process loader is unavailable.
- PR #20 dynamic per-process page-table allocation, page ownership and teardown remain future work.
- main does not contain PR #36; the feature branch remains separate and unmerged.

## Next gates
1. Add/run a dedicated RV64 S-Mode kernel workflow on the integrated XEXE head.
2. Boot the kernel ELF through OpenSBI/QEMU and add serial assertions for odd-entry rejection and aligned-entry acceptance through the kernel validator.
3. Keep PR #36 stacked on PR #16; do not merge the child independently.
4. Continue dynamic Sv39 allocation/ownership/teardown in PR #20 separately.
5. Re-run full Core regression after any shared integration or merge-base change.

## Session honesty
This checkpoint records completed GitHub API Actions metadata on 2026-12-08. It does not claim a continuous three-hour run. No source-code integration or QEMU execution is claimed in this verification pass; the new commit is documentation-only.