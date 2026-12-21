# Spec: 0047 - Cross-platform foundations (M46 / Phase 0b-crossplatform)

Status: APPROVED (2026-12-21)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-21):** “/objective M46 — Fondations multiplateformes et macOS”
- **Restated:** Keep Windows as the primary development environment. Build and test Aurore's portable CPU modules and native tools on Apple Silicon, deliver Mac-only work with the Windows PC off, and prepare one UI renderer for Vulkan and future Metal.
- **Research:** [synthesis, tools and CI](research.md), [platform](platform.md), [build](build.md), [ImGui](imgui.md). Baseline 1ff8b9a.
- **Out of scope:** Metal device, swapchain, rendered Mac editor, Mac GPU parity (M47–M49), UI redesign (M50), MoltenVK, Intel Mac, world streaming and a dedicated Vulkan transfer queue.

### Decisions

| ID | Question | Options and consequences | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | Platform scope and constitution | A. Add arm64 macOS and all portable CPU tests. B. Limit Mac to core logic and carry integration risk into M47. | A. Amend constitution §3 and ADR-0001, keep Windows primary, C++23, native AppleClang and stable Xcode. | A — “ok je valide” (2026-12-21) |
| D2 | Window, input and dialogs | A. SDL3 on Mac with AppKit dialogs. B. Cocoa and GameController with more native code. C. SDL3 on both, replacing Windows integration. | A. Restrict the dependency to Mac and preserve Win32 and GameInput. | A — “ok je valide” (2026-12-21) |
| D3 | ImGui drawing | A. One editor renderer on the RHI with generic blend, clip and frame safety. B. Upstream renderer per backend, less initial work but two native bridges and a roadmap amendment. | A. Validate on Vulkan before Metal. | A — “ok je valide” (2026-12-21) |
| D4 | Native tooling | A. Deliver same-user Unix socket, CLI fixture and compiled Metal libraries now. B. Defer those integrations to M47 and amend ADR-0040 and ADR-0043. | A. Prove the existing commitments without a GPU backend. | A — “ok je valide” (2026-12-21) |
| D5 | Mac runner and trust | A. M2 Pro under a separate non-admin account, on demand, trusted private work only. B. GitHub-hosted arm64, isolated and metered, subject to a spending ceiling and capacity probe. | A. No paid compute or persistent service by default. | A — “ok je valide” (2026-12-21). Replaced by B without cost, [2026-12-22](#plan-amendments) |
| D6 | Checks with PC off | A. Native checks for platform-private PRs, both hosts for shared work. B. Also allow a paid hosted Windows lane for shared CPU checks after toolchain proof. | A. Amend ADR-0039 and constitution §6 applicability. Keep full matrices, protected gate and real hardware checks. | A — “ok je valide” (2026-12-21) |
| D7 | Host and task order | A. Skip only independent host-incompatible pending tasks. B. Stop and change machines at every mismatch, revising ADR-0039 Decision 10. | A. Keep recovery, blocked tasks and dependency order binding. | A — “ok je valide” (2026-12-21) |

D7 incorporates the human's clarification “pourquoi pas juste mettre any, windows et mac?” (2026-12-21). Only `any`, `windows` and `mac` are valid. GPU, UI and hardware requirements belong to validation. Windows remains primary.

### Plan amendments

- **2026-12-22, D5 — hosted Mac.** The repository became public, so standard GitHub-hosted machines are free and a
  self-hosted runner is forbidden ([ADR-0049](../../../docs/decisions/ADR-0049-public-release.md),
  [ADR-0050](../../../docs/decisions/ADR-0050-hosted-ci-runners.md)). The human was offered a hosted Mac, added as soon as T004
  builds the engine core, and answered “Mets à jour le plan”. T004a is new, T015a no longer installs a runner, and T016 and
  T017 no longer depend on a powered-on machine. D6 option A stays: a hosted Windows machine now runs the shared checks,
  also without cost. The M2 Pro stays the machine for real windows, input, GPU and memory measurements.

### Bundle

- **ADRs:** [0047](../../../docs/decisions/ADR-0047-cross-platform-foundations.md) and [0048](../../../docs/decisions/ADR-0048-host-aware-delivery.md), both accepted.
- **Milestone:** M46 after M45, one feature 0047-cross-platform (F4701). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for /next after registration:** 0047:T001 on Windows.
- **Still needs the human:** Mac access, physical input and display checks where automation cannot establish behavior, GPU and UI acceptance as required.

### Execution rule

/next executes the approved bundle one task or eligible light batch at a time.
Stop for a material deviation, destructive or irreversible action, new dependency or public format beyond approval,
a GPU/UI check needing a human or two failed diagnosis-and-fix cycles. No permission to spend, to use a larger paid machine or to enroll a runner.

## Requirements

- **R1. Host-aware delivery.** Preserve PR recovery, dependency barriers and same-head protected merge. A real docs PR and a Mac-only code PR can complete without Windows. Unknown and shared changes require both platforms. Keep one backlog and fail closed.
- **R2. Native build.** On the M2 Pro, 16 GB, current public macOS, use pinned native dependencies and documented presets. Build without Vulkan SDK, Windows SDK or Rosetta. Provide equivalent POSIX developer commands, diagnostics and reproducible clean and cached builds. Keep Windows presets operational.
- **R3. CPU parity.** Discover and pass the portable CPU inventory by case and module, including engine jobs, Jolt, scene and asset round trips, renderer planning, residency, editor logic and CLI. Justify and cover host-specific cases elsewhere. No empty or silently reduced suites.
- **R4. Platform interface.** Isolate native window and UI hooks. Preserve Windows input, event order, capture, gamepad, dialogs, DPI and surface behavior. Prove the Mac counterpart with real windows, input and dialogs on Apple Silicon.
- **R5. UI renderer.** Drive ImGui through the RHI. Remove native rendering dependencies from editor panels. Preserve fonts, docking, clipping, callbacks, picking, previews and frame-safe resource ownership. Require Windows visual and performance evidence.
- **R6. Toolchain.** Build native GPU layouts, Slang permutations and Metal libraries with exact manifest lookup. Preserve Windows probes, hot reload and diagnostics. Verify Mac jobs and native process and watcher behavior.
- **R7. Local automation.** Keep one CLI and RPC boundary. Test private Mac transport with an actual client/server pair, enforce same-user access and bounded teardown. Preserve Windows automation, scenarios and golden comparisons.

## Exit criteria

All seven requirements have evidence on their applicable hosts, including the [demo](plan.md#human-demo),
full applicable CI on the final head, full Windows goldens, clean Vulkan logs and an explicit coverage inventory.
[KI-0001](../../../docs/known-issues.md) separates local GPU evidence from CI.
[TD-0005 and TD-0009](../../../docs/technical-debt.md) require attention during sanitizer and preview validation.
A compile on Windows cannot close a Mac check.
