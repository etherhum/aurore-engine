# M46 research — cross-platform foundations

Windows x64, 2026-12-21, 1ff8b9a. Objective as given: “M46 — Fondations multiplateformes et macOS”.
The planning goal is to build, test and deliver Mac work from Apple Silicon while preserving the Windows Vulkan editor.

## Findings and sources

- [Build and test inventory](build.md) covers PROC-4 and PROC-10. The current 1,427 MSVC Debug cases are a starting inventory, not an arm64 pass count ([M45](../0046-jobs-and-scale/tasks.md)). The portable boundary must be drawn at link time. Even CPU tests currently inherit the Vulkan SDK. Check every omission by name.
- [Windows and Mac platform research](platform.md) covers CORE-7. The existing Window class can stay. Raw messages, ownership, pixel size, relative capture and platform-specific dependencies need isolation.
- [ImGui research](imgui.md) covers RHI-6. New generic drawing capabilities are needed even with no Mac GPU backend. The old texture IDs depend on Vulkan descriptor lifetime. Viewport captures alone miss the editor UI.
- [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) reserves native Metal rendering for M47–M49. [ADR-0045](../../../docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md) requires the enkiTS port to be tested on Mac. [ADR-0041](../../../docs/decisions/ADR-0041-agent-agnostic-workflow.md) calls for POSIX tooling. The platform restriction in [constitution §3](../../memory/constitution.md) and [ADR-0001](../../../docs/decisions/ADR-0001-cpp-standard-and-platform.md) must be amended explicitly.

## Earlier promises that affect M46

[ADR-0043 Decision 4](../../../docs/decisions/ADR-0043-backend-neutral-rhi.md) includes Mac shader libraries.
[ShaderFormat](../../../engine/rhi/include/aurore/rhi/shader.hpp) distinguishes SPIR-V and Metal source only.
The [Windows probe](../../../tests/test_metal_probe.cpp) has an empty failure list at this revision.
Apple [documents precompilation](https://developer.apple.com/documentation/metal/building-a-shader-library-by-precompiling-source-files)
and [additional Xcode components](https://developer.apple.com/documentation/xcode/downloading-and-installing-additional-xcode-components).
Check the Metal tools on the host. Require an actual library for each permutation and a distinct manifest format.

**Result (T007, 2026-12-22, Slang 2026.13.1, Metal 32023.928):** the source probe was not enough. Apple's compiler refused
25 of the 61 permutations, every reader of the bindless table. With a table of 16,384 textures in Metal
([ADR-0043 amendment](../../../docs/decisions/ADR-0043-backend-neutral-rhi.md)) all 61 compile. A compute shader reading eight
textures through such a table gave the right values on an M2 Pro with API validation. slangc renames `main` to `main_0`,
so the manifest gives each library its own entry. Seven push-constant records differ in Metal:
[KI-0026](../../../docs/known-issues.md). Libraries are not reproducible byte for byte.
MSL emission alone does not establish Apple compiler acceptance or GPU parity.

[ADR-0040 Decision 1](../../../docs/decisions/ADR-0040-agent-tooling.md) requires a same-user Unix socket.
[AutomationPipe](../../../editor/automation_pipe.cpp) builds an ACL from TokenUser and uses a 10 s I/O timeout.
[CLI entry](../../../tools/aurore_cli/main.cpp) launches via CreateProcessW.
Apple's [getpeereid](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man3/getpeereid.3.html)
reports effective peer credentials. Verify both ends and reject a mismatch before parsing.
Use the real client and transport around a test handler before the Mac editor exists. No socket exposed to the network.
The renderer-dependent CLI commands need a clear unavailable result on Mac until the renderer exists.

## CI, cost and trust (PROC-9)

**Superseded on 2026-12-22.** This section studied a private repository. The repository is now public, where
[standard hosted machines are free](https://docs.github.com/en/billing/concepts/product-billing/github-actions), and its CI already runs
on them ([ADR-0050](../../../docs/decisions/ADR-0050-hosted-ci-runners.md)). The
[`xcode-27` image](https://github.com/actions/runner-images/blob/main/images/macos/xcode-27-arm64-Readme.md), read that day, has macOS 27.0.1,
Xcode 27.3 (27C47, the build T003 verified), CMake, Ninja and PowerShell 7. Its default Xcode is 27.1, so the job must select one.
It does not list the Metal toolchain. The standard arm64 machine is much smaller than the M2 Pro, so T004a measures memory and time.

Every one of six job definitions in [CI](../../../.github/workflows/ci.yml), including classification,
state and the protected gate itself, targets self-hosted Windows x64. Adding a Mac job alone cannot deliver a Mac PR with the PC off.
[Runner history](../../../docs/setup/self-hosted-runner.md) records the billing constraint and solo-maintainer trust model.
[ADR-0039 Decisions 5 and 10](../../../docs/decisions/ADR-0039-workflow-v2.md) require a working gate and a dependency-safe host choice.
[Change scope](../../../scripts/ci_change_scope.ps1) already inspects the full delta without rename detection.
Extend those conservative rules. Never trust a task label to waive a check.

- GitHub documents [runner prices](https://docs.github.com/en/billing/reference/actions-runner-pricing),
  [private runner sizes](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)
  and [included usage](https://docs.github.com/en/billing/concepts/product-billing/github-actions).
  Standard private arm64 Mac is listed with 3 cores, 7 GB RAM and 14 GB storage. Standard x64 Windows has 2 cores, 8 GB RAM and 14 GB storage.
  At listed rates beyond included usage, 20 billed Mac minutes cost USD 1.24, 20 Windows minutes USD 0.20 and 2 Linux minutes USD 0.012.
  Ten such runs total USD 14.52 before storage and taxes. This is a scenario, not measured duration or an account quote.
  Disk, vcpkg cache, compiler availability, billing allowance and budget remain unverified.
- Self-hosted compute has no GitHub runner-minute charge. Hardware, electricity, administration and storage remain.
  [GitHub runner setup](https://docs.github.com/en/actions/how-tos/manage-runners/self-hosted-runners/add-runners)
  and the repository's [trust assumptions](../../../docs/setup/self-hosted-runner.md#security-note-read-first)
  matter because repository workflows execute with the runner account's permissions. Prefer one dedicated non-admin Mac account,
  no access to the developer's credentials, trusted private repository only and no persistent service by default.
  This requires the Mac online for Mac checks. GitHub-hosted runners isolate jobs but require a cost limit and feasibility proof.
  No runner has been installed and no spending has been authorized.
- Preserve the five Windows configurations and full analysis on schedule, dispatch and convergence.
  Add a Mac CPU matrix. Require both platforms for shared changes. A narrowly classified Mac-only PR can require native
  Mac Debug, ASan, changed-file analysis and formatting without Windows. Docs still require state and scope.
  An alternative is hosted Windows for shared CPU work from the Mac, with the same checks and a validated toolchain.
  An unavailable required runner must never turn a skipped job into success.
- [State verification](../../../scripts/verify_project_state.ps1) rejects every earlier incomplete task, whereas
  [generation](../../../scripts/update_state.ps1) selects the first incomplete row. A host field alone would create contradictory instructions.
  Use one dependency-aware selector for both, delivery recovery and the protocol. Preserve strict order in historical ledgers.
  Test a Mac-only change, a mixed rename, an unknown path and a missing result with the Windows runner unavailable.

## Limits

No physical Mac, gamepad, second display, Apple toolchain, fresh install or hosted build has been verified here.
The first Mac probes must capture exact versions and resource use. A failed probe is a reason to revise the plan,
never to claim support from the Windows source probe or to remove a test.
