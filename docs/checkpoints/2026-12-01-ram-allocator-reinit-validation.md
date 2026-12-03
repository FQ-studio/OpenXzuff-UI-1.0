# 2026-12-01 — RAM allocator preflight and reinitialization validation

## Repository state

- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Work branch: `feat/gravity-ai-gail-arithmetic`
- PR: [#18 — Add GAIL runtime and Gravity AI arithmetic engine](https://github.com/FQ-studio/OpenXzuff-UI-1.0/pull/18)
- PR state at checkpoint: open, mergeable, base `feat/fdt-ranges-root-translation`; not merged to `main`.
- Previous tested code head: `10bd37215f35528c937a1288451e59be494af3ec`.
- New test-only head: `5693456a0a5009c187e67156630ba88ce4f42a9b`.

## Allocator change inspected

Commit `10bd372` changes `kernel/src/page_alloc.rs` so every RAM range's
page-alignment round-up is checked before the allocator populates its ledger or
free stack. The allocator clears its lengths at the beginning of init, gathers
RAM and reserved ranges, preflights all RAM starts with checked addition, and
only then iterates pages. A malformed late range therefore cannot leave pages
from an earlier range partially installed.

The same commit adds host test
`invalid_late_ram_range_does_not_leave_partial_allocator_state`, checking
that a valid first RAM range followed by a near-`usize::MAX` range returns
`AllocError::InvalidAddress` and leaves zero managed/available pages.

## Additional regression test added

Commit `5693456a0a5009c187e67156630ba88ce4f42a9b` adds
`kernel/allocator-tests/tests/page_allocator_reinit.rs` with
`failed_reinitialization_is_empty_and_recoverable`.

The integration test:
1. Initializes an allocator from a valid four-page RAM map.
2. Allocates a page to prove the allocator contains live state.
3. Reinitializes with a map containing a valid first range and a malformed
   late range whose align-up overflows.
4. Requires `InvalidAddress`, zero managed/available pages and no allocation.
5. Reinitializes with the valid map again and requires all four pages to be
   available.

This extends the original fresh-instance test to cover reuse of an already
populated allocator and recovery after a failed initialization.

## CI evidence on the previous exact code head (10bd372)

All listed runs were triggered for PR head
`10bd37215f35528c937a1288451e59be494af3ec` and completed successfully on
2026-11-30/2026-12-01 UTC.

- Gravity AI GAIL/GNB PR [#46534404890](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534404890):
  C++20 host targets built; CTest **2/2**; Clang/LLD emitted a real RV64 ELF;
  converter produced an **8,216-byte GNB v1**; checksum/segment verification
  and malformed ELF/GNB negative tests passed.
- RV64 S-Mode Kernel PR [#46534404824](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534404824):
  Rust host tests **151 passed, 0 failed**; RV64 ecall adapter and kernel ELF64
  cross-build succeeded; OpenSBI + QEMU smoke passed required assertions for
  FDT UART/PLIC discovery and mappings, UART loopback, PLIC dispatch, UART RX
  burst, process-owned VFS isolation, process exit handle cleanup, Sv39/W^X,
  timer preemption/context switching and scalar IPC.
- OpenXzuff UI Core PR [#46534404867](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534404867):
  root CTest **19/19**; Xzuff Go compiler and .xexe fixture; Gravity RV64 NDK
  object build with disassembly containing `ecall`; Android ARM64 xgo,
  xzuff-go and xzuff-check cross-build/package; Luau runtime and .lap smoke;
  JavaScript **2/2**, Lua **2/2**, OpenXzuff3D **1/1**, render smoke and
  rendered-image verification all passed.
- VisionFive 2 readiness PR [#46534404816](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534404816):
  host CTest **19/19** and board-contract checks passed; this is not a physical
  board boot.
- Win32 Gravity Bridge PR [#46534404806](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534404806):
  RV64 adapter cross-compile and host bridge CTests **2/2** passed.

The same previous code head also has successful push-triggered RV64
[#46534398174](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534398174),
Core [#46534398123](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534398123),
and VisionFive 2 [#46534398205](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46534398205).

## Validation status of the new test head (5693456)

The following workflow results now refer to exact code head
`5693456a0a5009c187e67156630ba88ce4f42a9b`:

- RV64 S-Mode Kernel push [#46593205309](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593205309):
  **SUCCESS**. Host library suite **151/151 passed** and the new integration
  test `failed_reinitialization_is_empty_and_recoverable` **1/1 passed**.
  RV64 kernel ELF64 build and OpenSBI + QEMU smoke completed successfully.
  QEMU serial assertions include FDT UART/PLIC discovery and mappings, UART
  loopback, PLIC dispatch, UART RX burst, process-owned VFS capability checks,
  process exit cleanup, Sv39/W^X, timer preemption and IPC.
- RV64 S-Mode Kernel PR [#46593210797](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593210797):
  **SUCCESS** with the same **151 + 1** test split and RV64/QEMU checks.
- Gravity AI GAIL/GNB PR [#46593210714](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593210714):
  **SUCCESS**; CTest **2/2**, 8,216-byte GNB v1 conversion, checksum/segment
  verification and malformed ELF/GNB negative tests passed.
- Win32 Gravity Bridge PR [#46593210890](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593210890):
  **SUCCESS**; host bridge CTests **2/2** and RV64 adapter cross-compile passed.
- VisionFive 2 push [#46593205264](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593205264)
  and PR [#46593211154](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593211154):
  **SUCCESS**; host CTest **19/19** and board-contract checks passed. This is
  not physical-board boot.
- OpenXzuff UI Core push [#46593205259](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593205259)
  and PR [#46593210820](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46593210820):
  still **in progress** at the last poll. The previous exact code head
  `10bd372` had Core CTest **19/19**, Gravity NDK object/disassembly check,
  Android ARM64 xgo toolchain build/package, Luau runtime/.lap smoke,
  JavaScript **2/2**, Lua **2/2**, OpenXzuff3D **1/1**, and render verification
  all passing. Those prior results are not substituted for the new head.

The branch head is now `756a117cc7b71880e7dd57d85c16a6211ba435ee`;
the only change after tested code head `5693456` is this checkpoint
documentation commit. No kernel, GNB, GAIL or Core source changed after the
tests above.

## Warnings and scope limits

- The RV64 kernel job on `10bd372` reported **23 non-fatal Rust warnings**.
- The Core job emitted vendored Luau warnings, including bidi-character
  diagnostics for U+200E in its Confusables data and two unused-parameter
  warnings in `Ast.h`; the build and smoke steps still completed.
- VisionFive 2 results are host/contract checks, not physical hardware boot.
- The Gravity RV64 NDK currently builds freestanding C object code; it is not
  yet a full linkable SDK/NDK with CRT, libc, C++ runtime and application loader.
- Win32 bridge validation is host mock plus RV64 adapter code generation, not
  Windows game execution.
- GNB converter/verifier validation does not establish a kernel GNB loader.
  GAIL tokenizer/parser/source generation and a trained neural multilingual
  chat model remain unimplemented.

## Next engineering steps

1. Confirm the new reinitialization integration test on head `5693456`.
2. Continue allocator transactional/error-path coverage and keep the fixed
   64 MiB capacity behavior explicit.
3. Implement the kernel GNB loader only after defining process memory ownership,
   segment placement, BSS zeroing, W^X and rollback semantics.
4. Replace GAIL substring checks with a tokenizer, parser and AST.
5. Continue independent process address spaces, lifecycle/reaping and
   persistent storage as separate validation gates.
