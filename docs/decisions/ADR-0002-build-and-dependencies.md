# ADR-0002: Build system and dependency management

Status: ACCEPTED (2026-08-18)
Amended: 2026-12-03 — human-approved in a Claude Code session (selection **Tu lances winget en admin**): sccache 0.20.1 (Mozilla, Apache-2.0) is a required CI build tool, installed machine-wide with `winget install --id Mozilla.sccache --version 0.20.1 --scope machine`. It is a compiler launcher, not a linked dependency, and is opt-in locally (`-DCMAKE_CXX_COMPILER_LAUNCHER=sccache`). With it, MSVC-style debug info is embedded in objects (`/Z7`). Removing the launcher restores the previous build unchanged.

## Context

A multi-year, multi-module C++ project (engine/editor/runtime/game/tests)
needs a reproducible, cross-toolchain build with manageable third-party
dependencies, on Windows first but not locked to it.

## Problem

Which build system and dependency management strategy should Aurore adopt?

## Options

- **CMake + Ninja + CMake Presets**, dependencies via:
  - (a) vcpkg manifest mode (`vcpkg.json` + `vcpkg-configuration.json`,
    classic mode disabled) — curated ports, binary caching, `find_package()`
    integration, actively maintained by Microsoft, the de facto standard for
    Windows-first C++ projects in 2026.
  - (b) CMake `FetchContent` for everything — simpler for header-only/
    small/actively-co-developed libraries, but poor at conflict detection
    across transitive dependencies and worse for prebuilt/binary caching.
  - (c) Conan — good dependency resolver, but smaller Windows-first
    ecosystem overlap with our expected dependency set (Vulkan tooling,
    Jolt, Tracy, Dear ImGui) compared to vcpkg; adds a second package
    manager mental model without a clear win here.
- **Visual Studio solution files only** — rejected outright: not
  reproducible/scriptable, poor CI story, poor cross-compiler story.

## Decision

- Build system: **CMake (>= 3.28) + Ninja**, configured through
  **CMakePresets.json** (one preset per compiler x config: msvc-debug,
  msvc-release, clang-debug, clang-release).
- Dependency management: **vcpkg in manifest mode** is the default source
  of truth for third-party dependencies (`vcpkg.json`, pinned
  `builtin-baseline`). **CMake FetchContent** is reserved for: (1) libraries
  not available as vcpkg ports, (2) small header-only libraries the project
  wants to vendor/pin exactly, (3) our own future sub-repositories if we
  split them out. `find_package()` is called first per dependency; a
  dependency must not be declared through both mechanisms simultaneously.
- vcpkg is bootstrapped as a submodule-free tool (pinned commit recorded in
  `docs/setup/toolchain.md` and CI logs), not vendored into the repo.

## Consequences

- Reproducible builds across machines and CI via presets + a pinned
  baseline.
- Adding a new third-party dependency is a one-line `vcpkg.json` change in
  the common case — but per the constitution, adding a dependency is still
  a decision requiring justification (and human approval if "major").
- `_deps/` (FetchContent) and vcpkg's build trees are both git-ignored.

## Rejected alternatives

Conan rejected for ecosystem-overlap reasons above; FetchContent-only
rejected due to poor transitive-conflict handling documented widely in the
CMake community (see research.md for this ADR's feature).

## Future reconsideration criteria

Revisit if vcpkg baseline pinning becomes a recurring pain point, or if a
dependency we need is fundamentally incompatible with vcpkg's build model.
