# ADR-0001: Language standard and target platform

Status: ACCEPTED (2026-08-18)

## Context

Aurore is a from-scratch engine intended to demonstrate AAA-grade
engineering practice. The language/standard/platform choice affects every
other decision in the project.

## Problem

Which C++ standard, compiler(s), and initial target platform should Aurore
commit to?

## Options

- **C++20** — fully supported by both MSVC and Clang today, safest choice,
  but misses `std::flat_map`/`flat_set`, `deducing this`, and other
  ergonomics improvements useful for engine code (containers, CRTP-free
  polymorphism).
- **C++23** — MSVC Build Tools 14.51 (shipped in VS2026 18.6, May 2026)
  supports the large majority of C++23 under `/std:c++23preview`; only two
  minor language features remain (per Microsoft's C++ blog, April 2026).
  Clang 20.1.8 (bundled with VS2026) has partial-but-substantial C++23
  support. Risk: a small number of edge-case features may not compile on
  both toolchains simultaneously.
- **C++26** — too early; standard not finalized, compiler support is
  experimental at best in 2026.

## Decision

- Language standard: **C++23**, compiled with `/std:c++23preview` on MSVC
  and `-std=c++23` on Clang. Any C++23 feature that is not yet supported by
  both MSVC 14.51+ and Clang 20.1+ is avoided until support lands on both;
  such cases are tracked in `docs/technical-debt.md`.
- Primary compiler: **MSVC (Visual Studio 2026, v145 toolset)**.
- Secondary CI compiler: **Clang 20.x** (bundled with VS2026, `clang-cl` or
  native driver), used for CI diversity, faster local iteration options,
  and to catch MSVC-specific bugs.
- Target platform: **Windows 11** only, for now. The engine architecture
  (RHI abstraction, no direct OS calls outside a `platform/` layer, no
  assumption of a single graphics backend) must not make Linux/macOS/console
  ports structurally impossible later, but no work is done for those
  platforms until a milestone explicitly calls for it.

## Consequences

- We get modern ergonomics (ranges improvements, `flat_map`/`flat_set`,
  multidimensional subscript, `if consteval`, etc.) without waiting years.
- CI must build with both MSVC and Clang from day one to catch portability
  bugs early — this is cheap now and expensive to retrofit later.
- Any C++23 feature gated behind `/std:c++23preview` may change semantics in
  future MSVC updates; each such usage is called out in code comments and
  tracked.

## Rejected alternatives

C++20 was rejected only because C++23 support is close enough to complete
on both compilers to be usable now, and the ergonomic wins are meaningful
for a long-lived codebase — better to adopt early than migrate mid-project.
C++26 rejected as premature.

## Future reconsideration criteria

Revisit if: MSVC or Clang C++23 support regresses/stalls significantly, or
if a specific C++23 feature we rely on turns out to be unstable in
practice (tracked via `docs/known-issues.md`).
