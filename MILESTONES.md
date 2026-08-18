# Aurore Engine — Milestones

Each milestone below follows the required shape: objective, scope,
dependencies, features, architecture notes, tests, benchmarks, exit
criteria / Definition of Done, known risks. A milestone is DONE only when
its exit criteria are satisfied (Constitution Section 6 applies on top of
the exit criteria below).

Only **M0** is detailed in full right now; later milestones get this same
treatment when they become current, per the "don't pretend to know every
future decision" rule in `ROADMAP.md`.

---

## M0 — Project Foundation

**Status:** DONE (2026-08-18)

**Objective:** Stand up the repository, documentation system, tooling, and
CI so that engine implementation can begin on solid ground.

**Scope:** No engine/gameplay/rendering code. Only: docs, ADRs, CMake/vcpkg
skeleton (empty buildable "hello" target(s) per module directory), CI
skeleton, environment diagnostic script, quality tooling config
(clang-format, clang-tidy), first real spec for M1.

**Dependencies:** None (this is the root).

**Features:** See `FEATURES.md` IDs `F0001`-`F0010`.

**Architecture:** See ADR-0001, ADR-0002, ADR-0005. No renderer/ECS/etc.
architecture is decided yet beyond what those ADRs cover.

**Tests:** CI must successfully configure + build the empty skeleton with
both MSVC and Clang, Debug and Release.

**Benchmarks:** N/A at this stage.

**Exit criteria:**
- [x] Repository created on GitHub (private), pushed.
- [x] Constitution, AGENTS.md, ROADMAP, MILESTONES, FEATURES, STATUS exist.
- [x] ADR-0001..0005 accepted.
- [x] CMake + CMakePresets + vcpkg.json configure cleanly on Windows
      (verified: configure, build, and ctest all succeed with MSVC).
- [x] `scripts/verify_environment.ps1` passes on the dev machine (all
      PASS after installing/wiring Vulkan SDK, Clang, RenderDoc).
- [x] CI workflow runs on GitHub Actions (build matrix: MSVC/Clang x
      Debug/Release) and is green. — verified green 2026-08-18 (run 32147713431).
- [x] clang-format + clang-tidy configured (present in repo; CI enforces
      formatting, local runs pending toolchain PATH refresh).
- [x] First spec for M1 (Platform Layer) exists under `.specify/specs/`.

**Known risks:** GitHub Actions Windows runners may lack the Vulkan SDK by
default — must be installed/cached in the workflow; verified during CI
setup, tracked in `docs/known-issues.md` if problematic.

---

## M1 — Platform Layer

**Status:** PLANNED (not yet detailed — will be fleshed out when M0 exits)

**Objective (draft):** Windowing, input, application loop, logging, job
system v0, allocator scaffolding.

**Dependencies:** M0 DONE.

*(Full milestone detail to be written as part of the M1 spec, not
guessed at here.)*

---

## Future milestones (M2+)

One milestone per roadmap phase (Vulkan RHI, Rendering Foundation, ...).
Each is created in full detail (this same template) only when it becomes
the *next* milestone, to avoid pretending to know implementation details
years in advance — per the project's "roadmap is evolutive" rule.
