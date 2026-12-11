# 2026-12-05 — Gravity XEXE RV64 entry-alignment hardening

## Repository state

- Repository: FQ-studio/OpenXzuff-UI-1.0
- Base: PR #16 head `b9a41e197446219f9e3191dbad255bad4c8bab79`
- Work branch: `fix/xexe-rv64-entry-alignment`
- Scope: kernel-side validation of the existing code-only Gravity .xexe v1 image.

## Change made

RV64IMAC uses IALIGN=16, so instruction addresses must be at least 2-byte aligned. The previous XEXE validator checked that the entry point was inside the code payload, but did not reject an odd byte offset. Such an image could pass structural validation and then fault when the CPU attempts instruction fetch.

This change:

- Adds `XexeValidationError::MisalignedEntry`.
- Rejects odd absolute entry offsets after the existing range check.
- Reports a specific diagnostic: `entry offset is not 2-byte aligned for RV64IMAC`.
- Adds a negative fixture with entry offset `GRAVITY_XEXE_HEADER_SIZE + 1`.
- Keeps the valid compiler-generated entry at offset 32 unchanged.

## Files changed

- `Kernel/include/openxzuff/kernel/xexe_loader.hpp`
- `Kernel/src/xexe_loader.cpp`
- `tests/xexe_loader_test.cpp`

## Validation state

- Source changes were committed to this branch through GitHub.
- GitHub Actions results have not yet been inspected for this branch at checkpoint creation.
- Do not claim CTest, compiler build, QEMU, or hardware execution passed until a run on this branch reports success.
- This is a validation hardening change only. It does not implement the general .xexe process loader, memory mapping, linker, relocations, data/BSS segments, or runtime startup.

## Existing Xzuff Go / SDK / NDK baseline (PR #16)

The underlying PR #16 branch currently provides:

- A restricted Xzuff Go compiler accepting one `main() returns i32` constant expression.
- Compile-time checked i64 expression evaluation with final i32 range checking.
- RV64 Exit-stub emission into Gravity .xexe v1.
- Shared Gravity ABI / .xexe v1 constants in the SDK header.
- xgo create/check/test/build; `xgo run` correctly reports that a general process loader is missing.
- A freestanding RV64 C object NDK using `riscv64-unknown-elf-gcc`.
- Android ARM64 cross-build/package of the xgo/compiler/checker host tools.

PR #16 remains draft and unmerged. The compiler does not yet support variables or runtime arithmetic. The NDK does not yet provide a production linker, relocations, CRT, libc, or C++ runtime.

## Next gates

1. Run the focused XEXE validator CTest and full host CTest on this branch.
2. Run the relevant Runtime/Core and RV64 S-Mode/QEMU workflows against the same code head.
3. Design a versioned segment/data/BSS/relocation contract before implementing the linker.
4. Implement general user-process loading and startup before enabling `xgo run`.
5. Expand the Xzuff Go typed AST/IR and runtime code generation.

## 2026-12-06 follow-up — Actions evidence on exact PR head

Checked PR #36 head e738e6c231ea7401171e53bd5ce6970c901d2c5f.
PR remains OPEN, DRAFT, mergeable, and stacked on draft PR #16
(feat/xgo-cross-platform-host-cli). It must not be merged independently
of PR #16.

Successful runs for the exact head:

- Runtime/Core/OS Contracts/3D:
  https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830670
  job 145441693109 — SUCCESS. All 31 workflow steps completed. Host OS
  contracts/Xzuff Go build and tests, .xexe fixture, RV64 NDK configure/build,
  Android ARM64 xgo cross-build/package, Luau build/source/package smoke,
  JavaScript host tests, Lua CTest 2/2, OpenXzuff3D CTest 1/1, scene render,
  nonempty PPM verification and artifact upload completed. Artifact
  https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830670/artifacts/15900532478
- VisionFive 2 host/contract checks:
  https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830654
  job 145441693147 — SUCCESS; CTest 20/20, including gravity-xexe-validation,
  xzuff-go-xexe-validation and expression validation. Host validation only;
  not a physical board boot.
- Windows host smoke:
  https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/47447830668
  job 145441693485 — SUCCESS; selected Xzuff Go/CLI/XEXE CTest 15/15,
  including the odd-entry rejection fixture.

A prior push attempt on earlier head fed0a1de failed in the strict-warning
VisionFive host build because XexeValidationError::MisalignedEntry was not
handled by the diagnostic switch (-Werror=switch). The same earlier head
also failed Runtime/Core. Later commits added the missing switch case and
the final exact-head Runtime/Core, VisionFive and Windows runs all succeeded.
This was a fixed intermediate regression, not a failure on the final PR head.

## Scope and remaining validation gates

The change validates the existing code-only XEXE v1 format. Odd entry offsets
are rejected; RV64IMAC IALIGN=16 means 16 bits (2-byte alignment), not 16
bytes. The compiler-generated aligned entry at offset 32 remains valid.

No Gravity Kernel RV64 S-Mode/QEMU boot was run for this exact PR head.
VisionFive workflow is host contract validation, not board boot. The change
does not implement a general process loader, executable memory mapping,
data/BSS segments, relocations, dynamic linker, CRT or runtime startup.
xgo run must continue to report that the general loader is unavailable.

The default-branch commit listing has latest commit 1ca1a753 dated
2026-12-04; PR #36 is a separate branch and is not merged. Do not treat
the default branch as containing this work.
