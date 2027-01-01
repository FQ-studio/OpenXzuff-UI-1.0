# 2026-12-28 — Afternoon integration and verification checkpoint

## Repository and current evidence
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Previous checkpoint: ec99a63ff04abcb4fcf3212a1f1b130875c3343e (2026-12-27 afternoon).
- Working branch re-fetched: feat/task-address-space-metadata-switch.
- GitHub recent commit search (default-branch scope) found a new Volt Address Alias sequence on 2026-12-28:
  - 43b8a5dfb71a633c00fbf5a6e6decf04644aa4e1 — compiler VAA parser/semantic validation.
  - ae9e1da9fc9dd8e5de2f02f1048aec99ad8a31a5 — quoted alias references.
  - 751b49afcf69a2337447926f1acf14c498bb038d — valid fixture.
  - e2178b26536ec6e35cfbe44d2a4917a3604859d4 — circular alias rejection fixture.
  - d3cd0f035b5e76c33c855c0c47fae7b8308c31c7 — unknown alias rejection fixture.
  - 66e7e7fb21b87149b7362698b53c8b827498287b — duplicate alias rejection fixture.
  - 9996ba9fb5e785a0364a75d2c5c42f0820058659 — VAA compiler tests.
  - 051c94eb7c60a5caf3becde6269a1ba6695aa70c — VAA documentation.
- These commits are on the default-branch history; do not assume they are part of feat/task-address-space-metadata-switch.

## Volt Compiler / VCook findings
- PR #41: https://github.com/FQ-studio/OpenXzuff-UI-1.0/pull/41
- Head: d2171a6b9bf655f5d0000a5707bd4289c24aaf83; base main at 051c94eb7c60a5caf3becde6269a1ba6695aa70c.
- PR is open, non-draft, reported mergeable; 42 commits, 11 files changed (+435/-62).
- Scope: one executable `volt-compiler`; VCook is only its nickname. Adds a limited pipeline: parsed @main subset → AST → i32 semantic check → typed IR → verifier → RV64 codegen. It does not claim Clang/GCC parity or complete Volt Basic/AI/Hardware/Game.
- VAA is compile-time alias resolution/validation only. It does not emit load/store instructions or validate that an address is mapped or safe at runtime.
- Earlier exact-commit Actions for VAA sequence failed:
  - OpenXzuff Core run #1027, run ID 52208609139, on 051c94e.
  - OpenXzuff Core run #1020, run ID 52208553001, on 43b8a5d.
  - Additional PR run #1026 (52208597730) failed; VisionFive 2 run #737 (52208597671) failed.
- Decoded failure: CTest test `volt-default-main-executable-validation` failed at `FAIL: return_42 RV64 instruction bytes`; 24/25 tests passed on the 25-test run. Build and linking succeeded; later steps were skipped. The validator's diagnostic label is generic even though the CMake test supplies the default-main .exl with expected return 0.
- The current PR #41 head d2171a6 has new Actions queued at inspection:
  - Core run #1083, ID 52242485604.
  - VisionFive 2 run #767, ID 52242485587.
  - Volt Toolchain run #50, ID 52242485578.
  No result is claimed while queued. No Gravity RV64 S-mode run was returned for this head.
- The compiler and validator source were inspected. No code change was made because the latest head's exact test results were still queued and the failing payload was not reproduced locally. Treat machine-code mismatch as an unresolved regression gate, not fixed.

## Dynamic physical frame allocation candidate
- PR #40: https://github.com/FQ-studio/OpenXzuff-UI-1.0/pull/40
- Head: d59b9551ee3cc99407917b81cdab63a0a5fdb3da.
- Open draft; mergeable=false at inspection. Do not merge or cherry-pick without resolving base/stacking state.
- Adds `PageAllocator::alloc_pages` and `free_pages` for caller-provided batches of non-contiguous 4 KiB frames, with all-or-nothing batch release validation and no partial consumption on insufficient capacity.
- Exact-head PR Actions completed successfully:
  - RV64 S-Mode #841, run 51933540353; QEMU serial contains `Dynamic physical frame allocator: PASS; batch=4`.
  - OpenXzuff Core #926, run 51933540311; build, compiler, RV64 NDK, Android ARM64 xgo/package, Luau, JavaScript 2/2, Lua 2/2, OpenXzuff3D 1/1 and render smoke steps succeeded.
  - VisionFive 2 Readiness #723, run 51933540362.
- This is a useful integration candidate, not ownership metadata. PR documentation explicitly retains static 64 KiB heap and static bootstrap Sv39 tables; no dynamic process roots or page-table reclamation.

## Existing task-branch source audit
- Re-fetched `kernel/src/page_alloc.rs`: blob SHA 618dc92a858f93991a93dc314298b6588eabbdc8.
- It still has free_stack + ledger, 16,384-page ceiling (64 MiB), and no owner/kind/refcount token in alloc/free APIs.
- Re-fetched `kernel/src/vm.rs`: blob SHA faf71e8f625e2677919c6b3cc58c754e544fd8a3.
- It still declares static KERNEL_ROOT, USER_ROOT and static intermediate page tables.
- Therefore PR #40's batch allocator has not been shown integrated into the task branch by this audit; Dynamic Sv39 and ownership enforcement remain unimplemented there.

## Actions / local execution limits
- GitHub Actions and job logs were inspected through the connected GitHub integration.
- No local host build, local RV64 cross-build, or local QEMU process was run in this environment.
- No physical VisionFive 2 boot or SMP test was performed.
- No source changes to kernel or compiler were made in this run; no claim of fixed regression, Dynamic Sv39 completion, or production stability.

## Next gates
1. Recheck exact-head results for PR #41 (Core #1083, VF2 #767, Volt Toolchain #50); resolve the default-main .exl byte mismatch if it persists.
2. Inspect PR #40 mergeability/base relationship and its batch allocator API before integration; retain its explicit boundary from general heap/VM management.
3. Integrate batch frame API only through a reviewed change with host + QEMU regression.
4. Add page state/owner/kind/refcount metadata and adversarial ownership tests.
5. Only then add allocator-backed page tables, independent Sv39 roots, SATP lifecycle, TLB invalidation and reclamation.
