# Tasks: 0001 — Platform Layer (M1)

Status: BLOCKED on human answers to spec.md Q1 and Q2.

- [ ] T001 — Human decision: Q1 (job system scope for v0) and Q2 (logging:
      roll our own vs spdlog). Update spec.md/plan.md with the decision
      and, if spdlog is approved, add it to `vcpkg.json` with a note in
      this file's commit message referencing this task.
- [ ] T002 — `engine/platform`: `Window` interface + `Win32Window`
      implementation (create/show/resize/close, message pump).
- [ ] T003 — `engine/platform`: `InputState` snapshot + Win32 raw input
      wiring for keyboard + mouse.
- [ ] T004 — `engine/core`: logging system (per Q2 decision).
- [ ] T005 — `engine/core`: frame allocator (arena, per-frame reset).
- [ ] T006 — `engine/core`: tracked allocator (Debug-only leak/allocation
      diagnostics).
- [ ] T007 — `engine/core`: job system v0 (thread pool per Q1 decision).
- [ ] T008 — Application loop skeleton tying window + input + a per-frame
      callback together, with frame-time measurement.
- [ ] T009 — Unit tests for T002-T007 (see plan.md testing plan).
- [ ] T010 — Sample app under `samples/` demonstrating an open, resizable,
      cleanly-closable window with live input echoed to the log.
- [ ] T011 — Benchmark: job system array-sum vs single-threaded, baseline
      recorded.
- [ ] T012 — Convergence pass: verify code matches spec.md/plan.md, update
      `PROJECT_STATUS.md` and `FEATURES.md` (F0101-F0106), close M0 if not
      already closed, mark M1 exit criteria.

Tasks are intentionally small and dependency-ordered per AGENTS.md
Section 2. Do not start T002+ until T001 is resolved.
