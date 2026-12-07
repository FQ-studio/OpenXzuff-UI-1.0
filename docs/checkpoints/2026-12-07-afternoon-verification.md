# 2026-12-07 — Afternoon integration and verification checkpoint

## Repository snapshot

- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Verification date: 2026-12-07 (Asia/Kuala_Lumpur)
- Default-branch latest commit observed: `1ca1a7536e4f29ed6ec0aaa4d7d94b616874317c` (2026-12-04).
- XEXE work branch: `fix/xexe-rv64-entry-alignment`
- PR #36 head: `b6a7ada4afc705b99090cad9035e4c572027b6cd`
- PR #36 remains OPEN, DRAFT, mergeable, based on PR #16 branch `feat/xgo-cross-platform-host-cli`. Do not merge it independently of PR #16.

## Fresh GitHub Actions evidence

All three runs below were created on 2026-12-06 for the exact PR #36 head `b6a7ada4` and completed successfully:

1. Runtime/Core/OS Contracts/3D: [run 47617105497](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47617105497), job 145979632852 — all 31 steps completed successfully. Steps include OS contracts/Xzuff Go build and tests, XEXE fixture compile, RV64 bare-metal toolchain install, Gravity RV64 NDK configure/build, Android ARM64 xgo cross-build/package, Luau configure/build/source/package smoke, JavaScript build/test, Lua build/test, OpenXzuff3D build/test, scene rendering, PPM verification and artifact upload.
2. VisionFive 2 host/contract checks: [run 47617105498](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47617105498), job 145979633023 — all nine steps completed successfully, including strict-warning compilation, registered host tests and documented RV64 boot-contract/board-readiness gates. This is host/contract validation only, not physical-board boot or QEMU.
3. Windows host smoke: [run 47617105496](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47617105496), job 145979632808 — completed successfully.

## Important scope distinction

- The fresh Runtime/Core workflow includes an RV64 NDK example cross-build. It is not a Gravity Kernel S-Mode kernel build.
- The fresh VisionFive workflow is host/contract validation. It is not a physical VisionFive 2 boot and does not establish a QEMU S-Mode result.
- No new RV64 kernel ELF + OpenSBI + QEMU run was found for the 2026-12-07 verification snapshot.
- No new full regression was found on the default branch. Default branch remains behind the feature branch and must not be described as containing PR #36.
- PR #20 (runtime address-space metadata) remains OPEN/DRAFT. Its scope explicitly uses the two pre-provisioned bootstrap roots; dynamic per-process page-table allocation, ownership and teardown remain future work.

## XEXE RV64 alignment change

PR #36 adds `MisalignedEntry` validation for odd entry offsets. RV64IMAC IALIGN=16 means 16-bit (2-byte) instruction alignment. The earlier strict-warning regression on intermediate head `fed0a1de` was caused by an unhandled enum in a diagnostic switch; the final exact-head VisionFive and Runtime/Core runs above pass after the switch case was added.

This is validation hardening for the existing code-only XEXE v1 format. It does not implement a general process loader, segment mapping, data/BSS, relocations, linker, CRT or runtime startup. `xgo run` must continue to report that a general process loader is unavailable.

## Next actions

1. Add a dedicated Gravity Kernel RV64 S-Mode workflow on the integrated XEXE head.
2. Build the kernel ELF with the RV64 bare-metal toolchain and boot it through OpenSBI/QEMU.
3. Add QEMU assertions proving odd XEXE entry rejection and valid aligned entry acceptance through the kernel-side validator.
4. Keep PR #36 stacked on PR #16; do not merge the child independently.
5. Continue PR #20 separately; dynamic per-process Sv39 allocation and teardown are not yet implemented.
6. Re-run full Core regression after any shared integration or merge-base change.

## Verification honesty

This checkpoint records GitHub API run/job/step metadata inspected on 2026-12-07. It does not claim that a three-hour continuous session ran. No source-code integration or kernel QEMU execution is claimed in this checkpoint; only documentation was committed for this verification pass.
