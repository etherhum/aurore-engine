# Aurore Engine — Project Status

Last updated: 2026-08-18

## Current milestone

**M0 — Project Foundation: DONE.** Next: M1 — Platform Layer (blocked on
human decisions, see Blockers).

## Current feature

None active — M0 is closed. M1 cannot start until spec.md Q1/Q2 in
`.specify/specs/0001-platform-layer/` are answered by the human architect.

## Current task

Awaiting human decision on M1 spec.md Q1 (job system v0 scope) and Q2
(logging: spdlog vs in-house), per AGENTS.md's mandatory clarification
rule (both are CRITICAL/dependency-adding topics).

## Completed milestones

- M0 — Project Foundation (2026-08-18). Local build (CMake configure ->
  build -> ctest) and CI (GitHub Actions, MSVC + Clang, Debug + Release,
  clang-format) all verified green. See git history for the full trail of
  issues found and fixed during setup (vcpkg baseline, Vulkan SDK
  detection, VS path discovery, clang-cl warning flags).

## Blockers

- M1 (Platform Layer) implementation is blocked on human decisions for
  spec.md Q1 (job system v0 scope) and Q2 (logging: spdlog vs in-house).

## Known bugs

None currently open. See `docs/known-issues.md`.

## Technical debt

See `docs/technical-debt.md`. Currently tracked:
- TD-0001: Render Graph vs RHI ownership of synchronization is
  intentionally undecided until Phase 3 prototyping (see ADR-0003).

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow).

## Performance baseline

None yet — no runnable engine code exists.

## Next allowed tasks

1. Get a human decision on M1 spec.md Q1/Q2
   (`.specify/specs/0001-platform-layer/spec.md`).
2. Begin M1 tasks (`.specify/specs/0001-platform-layer/tasks.md`), starting
   with T002 (Win32 window), once Q1/Q2 are resolved.

Do not start engine/rendering implementation before M1's Q1/Q2 are
resolved.
