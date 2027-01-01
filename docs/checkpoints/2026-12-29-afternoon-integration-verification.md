# 2026-12-29 — Afternoon integration and verification checkpoint

## Repository
- Repository: FQ-studio/OpenXzuff-UI-1.0
- Working branch: feat/task-address-space-metadata-switch
- Prior checkpoint: 099e396a42afc39ad9570d05066ba9eface73243
- This checkpoint records verified GitHub evidence available on 2026-12-29. It does not claim a local build was run.

## Gravity Kernel working-branch source audit
- Re-fetched kernel/src/page_alloc.rs from feat/task-address-space-metadata-switch; blob SHA 618dc92a858f93991a93dc314298b6588eabbdc8.
- It remains the fixed-capacity allocator with free_stack and ledger, MAX_PAGES=16384 (64 MiB at 4 KiB/page). Its visible APIs include init, alloc, alloc_in_range, free and is_allocated; no owner/kind/refcount metadata is present.
- Re-fetched kernel/src/vm.rs; blob SHA faf71e8f625e2677919c6b3cc58c754e544fd8a3.
- VM still has static KERNEL_ROOT, USER_ROOT, static intermediate tables, and explicitly documents that switch_to_root accepts only the two bootstrap roots. It does include a bounded user heap mapped through the single built-in user root. This is not independent dynamic process roots or full Dynamic Sv39.
- No kernel source was modified in this run.

## PR #40 — dynamic physical frame batch allocation
- PR: https://github.com/FQ-studio/OpenXzuff-UI-1.0/pull/40
- Head: d59b9551ee3cc99407917b81cdab63a0a5fdb3da (from prior checkpoint record).
- Exact-head pull_request Actions retrieved on 2026-12-29:
  - RV64 S-Mode run #841, ID 51933540353 — completed SUCCESS.
  - OpenXzuff UI Runtime/Core run #926, ID 51933540311 — completed SUCCESS.
  - VisionFive 2 Kernel Readiness run #723, ID 51933540362 — completed SUCCESS.
- RV64 job 160567783477: host allocator tests, kernel ELF build, OpenSBI/QEMU boot and artifact upload steps all completed SUCCESS.
- Prior decoded QEMU serial evidence for this PR includes: "Dynamic physical frame allocator: PASS; batch=4".
- PR remains open and draft. Do not merge based on workflow success alone. PR documentation keeps the 64 KiB static heap and bootstrap Sv39 page tables as explicit limits. Batch allocation is not page ownership metadata, dynamic page-table allocation, or process-root reclamation.

## PR #41 — Volt Compiler / VCook
- PR: https://github.com/FQ-studio/OpenXzuff-UI-1.0/pull/41
- Updated PR body describes the current scope: single @main with compile-time integer expressions and @address_alias validation; AST; typed SSA-like i32 IR; verification; CSE, DCE and constant folding; RV64IM code generation; linear-scan register allocation and spill/reload self-tests.
- The PR explicitly says final accepted expressions are compile-time constants, so the optimizer folds the return expression to a constant. Register allocation/spill path is exercised directly by self-tests, not meaningfully by the final optimized constant-return path. Runtime variables, general runtime expressions, object files, linking and full ABI/function support remain unimplemented. This is not Clang/GCC parity.
- Exact commit c0c3b55afabff375bb1a202db9edf3a372b91389 has three pull_request workflows completed SUCCESS:
  - Volt Toolchain run #114, ID 52244722804.
  - VisionFive 2 Kernel Readiness run #808, ID 52244722813.
  - OpenXzuff UI Runtime/Core run #1148, ID 52244722761.
- Volt Toolchain job 161554932571 completed SUCCESS, including build and conformance tests.
- OpenXzuff Core job 161554932624 completed SUCCESS. All listed steps succeeded: OS contract + Volt compiler tests, .exl fixture compilation, Gravity RV64 NDK build, Android ARM64 cross-compile/package, Luau build/source/package smoke, JavaScript host build/test, Lua host build/test, OpenXzuff3D build/tests, render smoke, image verification and artifact upload.
- Earlier VAA compiler failure on commit 051c94e (run #1027) is superseded for PR #41's later exact commit c0c3b55 by the successful exact-commit runs above. The previous failure should not be reported as still failing on c0c3b55.
- A separate RV64 S-Mode workflow was not returned for c0c3b55 in the exact-commit query. VisionFive 2 readiness is a hosted contract workflow, not a physical board boot.

## Compiler source review
- Re-fetched language/xzuff-go/compiler/xzuff_go.cpp from main; blob SHA 522bb81912872aa08c0f5fce55d90c5ed855d493.
- The inspected source has RV64 code emission for signed i32 constants and self-test vectors for 0, 42, 65536, INT32_MIN and INT32_MAX. The PR #41 exact-head Volt Toolchain and Core workflows now pass, including compiler conformance and .exl fixture steps.
- VAA remains compile-time name/address resolution. It does not prove the physical address is mapped, permitted, or safe at runtime.
- VCook is a nickname for the single volt-compiler executable, not a separate compiler.

## Actions and execution boundaries
- GitHub-connected source retrieval, workflow run retrieval and job-step inspection were performed.
- No local host build, local RV64 cross-build or local QEMU process was run in this environment.
- QEMU evidence is from the PR #40 GitHub Actions job, not a locally launched emulator.
- No physical VisionFive 2 boot or SMP test was performed.
- No kernel/compiler source changes were made in this run.

## Next work
1. Review PR #40 base/mergeability and its API before integration; preserve its tested batch semantics.
2. Integrate batch allocation only through a dedicated reviewed change on the kernel task branch, then rerun host tests and QEMU on that exact head.
3. Add explicit PageOwner, PageKind, state and checked reference-count metadata with transactional allocation/release.
4. Add adversarial ownership tests: wrong owner/kind, double release, underflow, overflow, exhaustion and rollback.
5. Only then implement allocator-backed page-table allocation, independent Sv39 roots, SATP lifecycle, TLB invalidation and teardown.
6. Continue expanding Volt beyond compile-time constant expressions only with exact-head compiler, .exl validator, RV64 and regression evidence.
