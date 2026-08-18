# Aurore Engine — Feature Catalog

Status legend: `[ ]` Planned · `[~]` In Progress · `[x]` Implemented ·
`[!]` Blocked · `[-]` Deferred/Rejected

IDs are stable once assigned. Never renumber/rename an existing ID.

## M0 — Project Foundation

- [x] F0001 — Repository structure & documentation system
- [x] F0002 — Constitution & ADR process (constitution done, process live)
- [x] F0003 — CMake + CMakePresets + vcpkg skeleton (configure/build/test verified locally with MSVC)
- [x] F0004 — Environment diagnostic script (`verify_environment.ps1`)
- [x] F0005 — GitHub Actions CI skeleton (MSVC/Clang x Debug/Release) — verified green (run 32147713431)
- [x] F0006 — Code quality tooling (clang-format, clang-tidy, warnings-as-errors)
- [x] F0007 — Test framework wired (Catch2) with one smoke test (passing locally)
- [x] F0008 — opencode agent/skill wiring (`.opencode/`)
- [x] F0009 — First feature spec (M1 Platform Layer) authored
- [x] F0010 — Technical debt & known issues registries created

## M1 — Platform Layer

- [x] F0101 — Win32 window creation & message pump
- [x] F0102 — Input abstraction (keyboard/mouse baseline)
- [x] F0103 — Application/engine loop skeleton
- [x] F0104 — Logging system (spdlog)
- [x] F0105 — Job system v0 (thread pool, no dependency graph)
- [x] F0106 — Allocator scaffolding (frame allocator + Debug-only tracked allocator)

*(Further phases intentionally left un-detailed until their milestone is
current — see ROADMAP.md and MILESTONES.md.)*
