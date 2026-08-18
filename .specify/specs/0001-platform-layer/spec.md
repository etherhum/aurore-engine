# Spec: 0001 — Platform Layer (M1)

Status: DRAFT

## Summary

Establish the minimal platform layer required before any rendering work
can start: a Win32 window, an application/engine loop, basic input
plumbing, logging, and enough allocator/job-system scaffolding for later
phases to build on. This is the foundation for the first vertical slice
(Window -> Vulkan -> Triangle).

## Motivation

Per ROADMAP.md, Phase 2 (Vulkan RHI) depends on Phase 1 (Platform Layer).
No rendering code can be written before a window and a stable frame loop
exist.

## Requirements

- R1: Create and show a resizable Win32 window with a title, given
  width/height/title parameters.
- R2: Process the Win32 message pump without blocking the application
  loop; support clean shutdown (WM_CLOSE / Alt+F4 / close button).
- R3: Provide a minimal input abstraction: keyboard key down/up/pressed
  and mouse position/buttons, polled once per frame (event queue internal
  representation, polling API for consumers).
- R4: Provide a logging system with at least levels
  (trace/debug/info/warn/error/fatal), console sink, and a simple
  category/tag mechanism (e.g. "Platform", "Renderer").
- R5: Provide a frame allocator (linear/arena, reset per frame) and a
  general-purpose tracked allocator wrapper for leak/allocation diagnostics
  in Debug builds.
- R6: Provide a job system v0: a fixed-size worker thread pool with a
  simple task queue (no dependency graph yet — that's deferred, see Open
  Questions) sufficient to parallelize independent per-frame work later.
- R7: Provide an application/engine loop skeleton: fixed update capability
  (accumulator pattern) is out of scope for M1 (no simulation yet); loop
  only needs to pump the window, poll input, and call a per-frame
  callback, measuring frame time.

## Non-goals (explicitly out of scope for this spec)

- Any Vulkan/rendering code (Phase 2).
- Any ECS/scene representation (Phase 9-10).
- Full job system with dependency graph / work stealing (tracked as a
  future spec once real workloads exist to design against — avoid
  building it "because it might be needed").
- Gamepad/controller input (add when a feature actually needs it).

## Open questions (require human decision before/while implementing)

- Q1 (CRITICAL — threading model): Should the job system in this spec be a
  simple thread pool (fire-and-forget tasks), or should we invest in a
  task-graph/work-stealing design now, given it is much more expensive to
  retrofit later once systems depend on job semantics?
  Recommendation: start with a simple thread pool (R6 as written) and
  revisit task-graph/work-stealing design explicitly in a dedicated ADR
  once Phase 3+ workloads (parallel render prep, parallel ECS systems)
  exist to validate the design against — building it speculatively now
  risks over-engineering against unknown future requirements.
- Q2 (IMPORTANT — logging backend): Write our own minimal logger, or adopt
  a well-established header-only logging library (e.g. spdlog) via vcpkg?
  Recommendation: adopt spdlog (mature, header-only via fmt, vcpkg port
  available, avoids reinventing a solved problem) — but this is a new
  dependency and per the constitution must be explicitly justified/
  approved before adding it to `vcpkg.json`.

## Acceptance criteria

- A window opens, stays responsive, and closes cleanly.
- Input state (a few keys + mouse position) is observable each frame via a
  simple polling call.
- Log messages appear in the console with level/category/timestamp.
- A trivial per-frame job (e.g. summing an array split across workers)
  executes correctly and faster than single-threaded on a multi-core
  machine (measured, not assumed — ties into AGENTS.md's benchmark rule).
- Frame allocator resets every frame with no leaks reported by the
  tracked allocator in a short run.
