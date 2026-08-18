# Aurore Engine — Project Status

Last updated: 2026-08-18

## Current milestone

**M1 — Platform Layer: DONE.** Next: M2 — Vulkan RHI (no spec written
yet — must not start implementation before a spec/plan/tasks exist, per
AGENTS.md's core workflow).

## Current feature

None active — M1 is closed.

## Current task

Write the M2 (Vulkan RHI) spec under `.specify/specs/0002-vulkan-rhi/`
before any Vulkan code is written (per the project's "research ->
requirements -> spec -> plan -> tasks -> implement" rule). This includes
researching the RHI/Vulkan technology decisions flagged in ADR-0003 as
deferred (e.g. Render Graph vs RHI synchronization ownership, TD-0001).

## Completed milestones

- M0 — Project Foundation (2026-08-18). Local build and CI (GitHub
  Actions, MSVC + Clang, Debug + Release, clang-format) verified green.
- M1 — Platform Layer (2026-08-18). `engine/core` (logging via spdlog,
  frame allocator, Debug-only tracked allocator, job system v0) and
  `engine/platform` (Win32 window, input, application loop) implemented,
  tested (12 Catch2 tests, all green on MSVC+Clang x Debug+Release), and
  demonstrated via `samples/platform_demo`. Job system benchmark
  recorded (~3.4x speedup on the dev machine, see
  `docs/performance/job-system-baseline.json`).

## Blockers

None currently.

## Known bugs

None currently open. See `docs/known-issues.md`.

## Technical debt

See `docs/technical-debt.md`. Currently tracked:
- TD-0001: Render Graph vs RHI ownership of synchronization is
  intentionally undecided until Phase 3 prototyping (see ADR-0003). This
  becomes directly relevant once M2 (Vulkan RHI) begins.

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow).
Plus the two M1 decisions recorded in
`.specify/specs/0001-platform-layer/spec.md` (job system v0 = simple
thread pool; logging = spdlog).

## Performance baseline

- `docs/performance/job-system-baseline.json` — job system array-sum
  benchmark, ~3.4x speedup vs single-threaded on the dev machine (AMD RX
  7900 XTX host, exact CPU thread count logged in the file itself).

## Next allowed tasks

1. Write the M2 (Vulkan RHI) spec/plan/tasks under
   `.specify/specs/0002-vulkan-rhi/`, including required research on
   Vulkan 1.4 dynamic rendering, bindless descriptor indexing, and the
   Render Graph/RHI synchronization split (TD-0001).
2. Do not write Vulkan implementation code before that spec/plan exist
   and any CRITICAL open questions in it are resolved by the human
   architect.
