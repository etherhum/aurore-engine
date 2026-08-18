# Plan: 0001 — Platform Layer (M1)

Status: DRAFT — blocked on Q1/Q2 in spec.md being answered by the human
architect before implementation tasks begin (per AGENTS.md question
priority rules: threading model and new dependency are both CRITICAL/
human-approval-gate topics).

## Module layout (proposed)

```
engine/
  platform/
    include/aurore/platform/
      window.hpp
      input.hpp
      time.hpp
    src/
      win32_window.cpp
      win32_input.cpp
  core/
    include/aurore/core/
      logging.hpp
      allocators/frame_allocator.hpp
      allocators/tracked_allocator.hpp
      jobs/job_system.hpp
    src/
      logging.cpp
      job_system.cpp
```

`engine/platform` isolates all Win32-specific code, matching the project's
general principle of isolating platform/API-specific concerns (mirrors
ADR-0003's rule for Vulkan, applied here to OS calls).

## Design notes

- `Window` is an interface with a `Win32Window` implementation; no Win32
  types appear in its public header.
- `InputState` is a plain data snapshot produced once per frame from the
  platform's raw event queue; consumers never touch raw Win32 messages.
- `JobSystem` (pending Q1 answer) starts as: `submit(Fn)` returns a handle;
  `wait_all()` blocks until the pool drains. No priorities, no
  dependencies in v0.
- `TrackedAllocator` wraps `operator new/delete` in Debug builds only,
  recording call-site (via `std::source_location`) and reporting live
  allocations on shutdown.

## Testing plan

- Unit tests: input state transitions (key down -> pressed -> up),
  frame allocator reset behavior, tracked allocator leak detection
  (intentional leak in a test fixture, assert it's reported).
- Manual/system test: run the sample app, resize the window, close via
  each of the three methods in R2.
- Benchmark: parallel array-sum job vs single-threaded baseline, recorded
  to `docs/performance/job-system-baseline.json`.

## Dependencies to add (pending approval)

- spdlog (if Q2 resolved in favor of adopting it) — human approval
  required per constitution before adding to `vcpkg.json`.

## Task breakdown

See `tasks.md`.
