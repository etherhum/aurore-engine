# Tasks: 0041 - Agent harness

Milestone: M40
Feature-ID: F4101
Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T005, T006, T007, T008.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0040; `docs/architecture/code-map.md` for the editor slice.
- **Gates:** none beyond ADR-0040's batch (spec.md "Execution rule").

## Atomic tasks

- [ ] T001 — Build the editor's ImGui-free logic once, as a library.
  Weight: heavy
  Depends on: 0040:T005
  Requirements: spec.md R1; ADR-0040 Decision 6.
  Scope: `editor/CMakeLists.txt` (an `aurore_editor_core` static library for the ImGui-free sources, linked by `aurore_editor`); `tests/CMakeLists.txt` (link the library instead of compiling `../editor/*.cpp`); no source behavior change.
  Read: common read set; `editor/CMakeLists.txt`; `tests/CMakeLists.txt` lines with `../editor/`; the code map's editor rows.
  Acceptance: each editor logic file compiles once; `aurore_tests` links `aurore_editor_core`; all tests pass; the editor starts and renders as before.
  Validation: V-CPU (full `ctest`), V-LIVE smoke, V-CI.
  Evidence: pending.

- [ ] T002 — Move the editor state and frame steps out of `main()` into `EditorApp`.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2.
  Scope: `editor/main.cpp`, a new `editor/editor_app.{hpp,cpp}`; the lambdas become methods; no behavior change.
  Read: common read set; `editor/main.cpp` in ranges; the panels' entry points it calls.
  Acceptance: `main()` only parses arguments, builds `EditorApp` and runs it; the editor behaves as before (scene edits, undo, Play, import, save/load), with a clean validation log.
  Validation: V-CPU, V-LIVE (the editor scenarios above), V-CI.
  Evidence: pending.

- [ ] T003 — Route menu commands and shortcuts through a command registry with one result type.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3.
  Scope: `editor/command_registry.{hpp,cpp}` in `aurore_editor_core`; `MenuCommand` dispatch, shortcuts and the panels' actions; the existing result types and status channels converge on `CommandResult`.
  Read: common read set; `editor/menu_bar.{hpp,cpp}`; the result types the audit lists (`main.cpp` status channels).
  Acceptance: every menu item and shortcut runs a registered command; `list` returns each name and argument schema; disabled commands report why; tests cover dispatch, arguments and results.
  Validation: V-CPU (new registry tests), V-LIVE (menus and shortcuts), V-CI.
  Evidence: pending.

- [ ] T004 — Open a scene by flag, add New Scene, and log to a file and a ring buffer.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4.
  Scope: `editor/editor_args.*` (`--scene`, `--log-file`); a `scene.new` command and File > New Scene; `engine/core` logging (a file sink and an in-memory ring buffer with sequence numbers).
  Read: common read set; `editor/editor_args.cpp`; `engine/core/src/logging.cpp`; `editor/demo_scene.cpp`.
  Acceptance: `--scene` opens that scene instead of the demo scene; New Scene empties the scene through the history rules; `--log-file` holds every line; the ring buffer returns lines after a sequence number; tests cover parsing, the sink and the buffer.
  Validation: V-CPU, V-LIVE (flags and New Scene), V-CI.
  Evidence: pending.

- [ ] T005 — Make frames reproducible: an injectable clock, a fixed step and an explicit render size.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R5.
  Scope: a scene-clock interface used for sky time, fog drift, wind and the Play tick source; a fixed-step mode; the viewport render size settable independently of the panel.
  Read: common read set; `editor/main.cpp:423`, `editor/play_session.hpp:252` and their callers; the viewport target creation.
  Acceptance: with a fixed clock and size, two runs of the same scene produce identical frame inputs (tested on CPU); the interactive editor still uses wall time.
  Validation: V-CPU, V-LIVE (fog and grass still animate; fixed mode freezes them), V-CI.
  Evidence: pending.

- [ ] T006 — Capture the viewport's colour image to PNG.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R6; ADR-0017 (readback precedent).
  Scope: `rhi::Device::read_image_rgba8_sync` (region, bounded, outside recording) in the API, the Vulkan backend and the test devices; PNG writing through `stb_image_write`; a `view.capture` command with an output path.
  Read: common read set; `engine/rhi/include/aurore/rhi/device.hpp` (readback section); the Vulkan readback implementation; `tests/null_device.hpp`, `tests/counting_device.hpp`.
  Acceptance: the command writes a PNG of the final viewport image at the render size; colours match the screen on a known scene; invalid input returns an error result, not a crash.
  Validation: V-CPU, V-LIVE (capture compared with the screen), clang-asan locally, V-CI.
  Evidence: pending.

- [ ] T007 — Measure each scene-renderer pass on the GPU and label it.
  Weight: heavy
  Depends on: T006
  Requirements: spec.md R7.
  Scope: timestamp queries and debug labels on `CommandList` (API, Vulkan, test devices); the scene renderer's passes wrapped; per-pass GPU milliseconds in the Renderer tab.
  Read: common read set; `engine/rhi/include/aurore/rhi/command_list.hpp`; `engine/scene_renderer/src/scene_renderer.cpp` pass entry points (ranges).
  Acceptance: the Renderer tab lists each pass with its GPU time; RenderDoc shows the labels; unsupported timestamps show "n/a".
  Validation: V-CPU, V-LIVE (Renderer tab, a RenderDoc capture), clang-asan locally, V-CI.
  Evidence: pending.

- [ ] T008 — Converge M40 and give the human demo.
  Weight: heavy
  Depends on: T007
  Requirements: spec.md exit criteria; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; the full-matrix run on the converging head; the code map regenerated; docs (overview, known issues, debt) checked.
  Read: common read set; T001-T007 evidence.
  Acceptance: R1-R7 hold with evidence; the full matrix passes on this head; the demo steps are written for the human.
  Validation: V-DOC, full matrix (`gh workflow run CI --ref <branch>`), V-CI.
  Evidence: pending.
