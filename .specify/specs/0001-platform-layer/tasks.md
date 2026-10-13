# Tasks: 0001 — Platform Layer (M1)

Status: APPROVED (2026-08-18, Q1/Q2 per tasks.md T001); COMPLETE — historical milestone closed 2026-08-18; reconciled 2026-10-06.

- [x] T001 — Human decision (2026-08-18): Q1 -> simple thread pool for job
      system v0. Q2 -> adopt spdlog. `vcpkg.json` updated accordingly.
- [x] T002 — `engine/platform`: `Window` interface + `Win32Window`
      implementation (create/show/resize/close, message pump).
- [x] T003 — `engine/platform`: `InputState` snapshot + Win32 raw input
      wiring for keyboard + mouse.
- [x] T004 — `engine/core`: logging system (spdlog wrapper, per-category
      loggers).
- [x] T005 — `engine/core`: frame allocator (arena, per-frame reset).
- [x] T006 — `engine/core`: tracked allocator (Debug-only leak/allocation
      diagnostics, gated by `AURORE_TRACKED_ALLOCATOR_ENABLED`).
- [x] T007 — `engine/core`: job system v0 (thread pool per Q1 decision).
- [x] T008 — Application loop skeleton (`aurore::platform::Application`)
      tying window + input + a per-frame callback together, with
      frame-time measurement (`FrameClock`).
- [x] T009 — Unit tests for T002-T007 (12 Catch2 tests, see
      `tests/test_{frame_allocator,tracked_allocator,job_system,input}.cpp`).
- [x] T010 — Sample app (`samples/platform_demo`) demonstrating an open,
      resizable, cleanly-closable window with live input echoed to the
      log. Verified: window opens and stays responsive.
- [x] T011 — Benchmark (`benchmarks/aurore_bench_job_system`): array-sum
      job system vs single-threaded. Baseline recorded in
      `docs/performance/job-system-baseline.json` (~3.4x speedup measured).
- [x] T012 — Convergence pass: code matches spec.md/plan.md. All 12 tests
      passing on MSVC + Clang, Debug + Release (verified locally).
      `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated. M1
      closed.
