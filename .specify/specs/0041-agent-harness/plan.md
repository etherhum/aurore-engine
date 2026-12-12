# Plan: 0041 - Agent harness (M40 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Authority and starting boundary

- [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) owns the design; the audit's ED-1, ED-3, ED-4, ED-7, ED-9 to ED-11 and RND-6 findings are the starting evidence (re-verify each against the current code before changing it).
- Starting point: main after 0040:T005. `editor/main.cpp` (1,712 lines) holds the state; `editor/CMakeLists.txt` lists the editor sources; `tests/CMakeLists.txt` compiles 39 of them again.

## Order and slices

1. T001 library first: it moves files between targets only, so later tasks test editor code through one library.
2. T002 state object: mechanical extraction of `main()`'s locals and lambdas into `EditorApp`, in steps that keep the editor running (one commit per group of state).
3. T003 registry: wraps `MenuCommand` and the panel actions; panels keep their ImGui code and call commands.
4. T004 entry points: flags in `editor_args`, New Scene as a command, the log sink and ring buffer in `core` logging.
5. T005 determinism: a `SceneClock` interface injected where `main.cpp:423` and `play_session.hpp:252` read `steady_clock`; an explicit render size for the viewport target.
6. T006 capture: `Device::read_image_rgba8_sync` (Vulkan: copy to a host-visible buffer under a private fence), the null and counting test devices, `stb_image_write` PNG output, the `capture_view` command.
7. T007 GPU timings: a timestamp query pool per frame in flight, `begin_label`/`end_label` on `CommandList`, the scene renderer's passes wrapped, results shown in the Renderer tab one frame late.
8. T008 converges M40.

## Validation protocols

- **V-CPU:** msvc-debug configure and build, `ctest -L editor` (and the touched module labels), new behavioral tests per requirement.
- **V-LIVE:** the real editor on a temp copy of `projects/Sandbox` (`live-editor-check`), Vulkan validation clean, the changed path exercised (menus, flags, capture, timings).
- **V-CI:** the per-PR gate; the full matrix before convergence (T008).
- RHI changes (T006, T007) also run the clang-asan preset locally, because they touch memory mapping and lifetimes.

## Risks

- The `main()` extraction touches the wiring hub (1,712 lines): keep commits small, rerun the live editor after each step, and never change behavior in the same commit as a move.
- Readback must not stall frames: it is a synchronous, bounded, explicit command, never per frame.
- Timestamp queries need `timestampValidBits` on the graphics queue; absent support shows "n/a", not zero.
