# Tasks: 0042 - Editor automation

Milestone: M41
Feature-ID: F4201
Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T005, T005a, T005b, T005c, T006, T007, T008, T009. T005a-T005c came from 0041 (T005-T007) on 2026-12-13 ([ADR-0041](../../../docs/decisions/ADR-0041-agent-agnostic-workflow.md)).
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0040; `docs/architecture/code-map.md` for the touched slice.
- **Gates:** none beyond ADR-0040's batch (0041 spec "Execution rule").

## Atomic tasks

- [ ] T001 — Give every entity a persistent GUID saved in scene schema v6.
  Weight: heavy
  Depends on: 0041:T008
  Requirements: spec.md R1; ADR-0040 Decision 4; ADR-0009.
  Scope: an `EntityGuid` component created with every entity; scene save/load and the v1-v5 migration; undo, redo and duplicate; a lookup from GUID to entity.
  Read: common read set; `engine/scene` (serialization, `scene_migration.hpp`); `editor/edit_history.hpp` entity records; `editor/entity_ops.*`.
  Acceptance: GUIDs survive save, load, undo and redo; duplicates get new ones; v1-v5 scenes load with generated GUIDs and save as v6; tests cover each case.
  Validation: V-CPU (scene and editor labels), V-LIVE (save, reload, undo), V-CI.
  Evidence: pending.

- [ ] T002 — Read and set components as JSON through undoable commands.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2.
  Scope: `entity.get` and `entity.set` registry commands on the component serialization, one history step per set; errors for unknown entities, components or invalid JSON.
  Read: common read set; `engine/scene/include/aurore/scene/component_serialization.hpp`; the history's record calls.
  Acceptance: get returns every component of a GUID as JSON; set changes one component, undo restores it; invalid input leaves the scene untouched with an error result.
  Validation: V-CPU, V-LIVE (set a light's colour, undo), V-CI.
  Evidence: pending.

- [ ] T003 — Serve the command registry on a current-user named pipe.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3; ADR-0040 Decision 1.
  Scope: a pipe server thread (current-user DACL, bounded messages, JSON-RPC 2.0 framing); a queue drained once per frame in `EditorApp`; replies with frame numbers; captures after the frame finishes; `--automation` on by default with `--no-automation` to disable.
  Read: common read set; `editor/editor_app.*`; the registry.
  Acceptance: a test client runs commands and receives results with frame numbers; another user's process is refused; malformed and oversized requests get errors and leave the editor running.
  Validation: V-CPU (framing and queue tests), V-LIVE (a client drives the editor), V-CI.
  Evidence: pending.

- [ ] T004 — Add the `aurore` command-line tool.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4; ADR-0040 Decision 2.
  Scope: `tools/aurore_cli` (target `aurore`): subcommands scene, entity, camera, play, capture, logs, wait-frames, run; compact JSON output; exit codes; docs in `docs/setup/toolchain.md`.
  Read: common read set; the endpoint protocol from T003.
  Acceptance: from PowerShell, `aurore scene new`, `aurore entity create`, `aurore camera frame`, `aurore play step` and `aurore capture` work on a running editor; errors print JSON and exit non-zero; fixture tests cover parsing and output.
  Validation: V-CPU, V-LIVE (the commands above), V-CI.
  Evidence: pending.

- [ ] T005 — Serve the tool over MCP for any MCP agent.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R5.
  Scope: `aurore mcp` (stdio JSON-RPC: `initialize`, `tools/list`, `tools/call`, image content for captures); tools from the registry schemas; a project `.mcp.json`.
  Read: common read set; the MCP transport and tools pages ([research](../0041-agent-harness/research.md)).
  Acceptance: an MCP client (Claude Code, Codex or opencode) lists the Aurore tools and uses them to create an entity, frame it and return a capture as an image; framing tests pass against the spec's message shapes.
  Validation: V-CPU (framing fixtures), V-LIVE (an agent session using the tools), V-CI.
  Evidence: pending.

- [ ] T005a — Make frames reproducible: an injectable clock, a fixed step and an explicit render size.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R9 (moved from 0041 R5 by ADR-0041).
  Scope: a scene-clock interface used for sky time, fog drift, wind and the Play tick source; a fixed-step mode; the viewport render size settable independently of the panel.
  Read: common read set; `editor/editor_app.cpp` (`scene_clock_start_`, `editor_seconds()`), `editor/play_session.hpp:252` and their callers; the viewport target creation.
  Acceptance: with a fixed clock and size, two runs of the same scene produce identical frame inputs (tested on CPU); the interactive editor still uses wall time.
  Validation: V-CPU, V-LIVE (fog and grass still animate; fixed mode freezes them), V-CI.
  Evidence: pending.

- [ ] T005b — Capture the viewport's colour image to PNG.
  Weight: heavy
  Depends on: T005a
  Requirements: spec.md R10 (moved from 0041 R6 by ADR-0041); ADR-0017 (readback precedent).
  Scope: `rhi::Device::read_image_rgba8_sync` (region, bounded, outside recording) in the API, the Vulkan backend and the test devices; PNG writing through `stb_image_write`; a `view.capture` command with an output path.
  Read: common read set; `engine/rhi/include/aurore/rhi/device.hpp` (readback section); the Vulkan readback implementation; `tests/null_device.hpp`, `tests/counting_device.hpp`.
  Acceptance: the command writes a PNG of the final viewport image at the render size; colours match the screen on a known scene; invalid input returns an error result, not a crash.
  Validation: V-CPU, V-LIVE (capture compared with the screen), clang-asan locally, V-CI.
  Evidence: pending.

- [ ] T005c — Measure each scene-renderer pass on the GPU and label it.
  Weight: heavy
  Depends on: T005b
  Requirements: spec.md R11 (moved from 0041 R7 by ADR-0041).
  Scope: timestamp queries and debug labels on `CommandList` (API, Vulkan, test devices); the scene renderer's passes wrapped; per-pass GPU milliseconds in the Renderer tab.
  Read: common read set; `engine/rhi/include/aurore/rhi/command_list.hpp`; `engine/scene_renderer/src/scene_renderer.cpp` pass entry points (ranges).
  Acceptance: the Renderer tab lists each pass with its GPU time; RenderDoc shows the labels; unsupported timestamps show "n/a".
  Validation: V-CPU, V-LIVE (Renderer tab, a RenderDoc capture), clang-asan locally, V-CI.
  Evidence: pending.

- [ ] T006 — Replay a scenario without a visible window.
  Weight: heavy
  Depends on: T005c
  Requirements: spec.md R6; ADR-0040 Decision 5.
  Scope: `--scenario <file> --out <dir>` in the editor (hidden window, fixed size and step, commands stamped by frame, Play input, PNG frames, log); `aurore scenario run`; a scenario file format documented beside the tool.
  Read: common read set; `editor/editor_app.*`; the clock and capture from 0041.
  Acceptance: the same scenario run twice gives identical PNGs on this PC; a failing command stops the run with an error and a log.
  Validation: V-CPU, V-LIVE (two runs compared byte for byte), V-CI.
  Evidence: pending.

- [ ] T007 — Compare scenario frames with 1080p reference images.
  Weight: heavy
  Depends on: T006
  Requirements: spec.md R7; ADR-0040 Decision 3.
  Scope: FLIP at a pinned release (vcpkg port or vendored header, license in `docs/setup/third-party-notices.md`); Git LFS for `tests/golden/**/*.png` and LFS checkout in CI; 8-12 canonical scenes; `aurore golden compare|update` with per-scene thresholds and error maps.
  Read: common read set; [research](../0041-agent-harness/research.md) "Reference images"; the scene samples in `projects/Sandbox`.
  Acceptance: the suite passes on this PC; a deliberate shading change fails it with an error map naming the scene; `update` rewrites references only on request.
  Validation: V-CPU, V-LIVE (pass and forced fail), V-CI.
  Evidence: pending.

- [ ] T008 — Run the reference suite without a human.
  Weight: heavy
  Depends on: T007
  Requirements: spec.md R8; ADR-0040 Decision 7.
  Scope: measure offscreen Vulkan under the runner service; if it renders, a CI job for the suite; if not, a `/next` validation step and a written proposal for an interactive-session runner; `live-editor-check` rewritten on the `aurore` tool.
  Read: common read set; `scripts/setup_ci_runner.ps1`; `docs/setup/self-hosted-runner.md`; `.claude/skills/live-editor-check/SKILL.md`.
  Acceptance: the measurement is recorded; the suite runs unattended in CI or in `/next`; KI-0001 is updated with what is now automated.
  Validation: V-CI (or the local step), V-DOC.
  Evidence: pending.

- [ ] T009 — Converge M41 and give the human demo.
  Weight: heavy
  Depends on: T008
  Requirements: spec.md exit criteria; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; the full-matrix run on the converging head; docs and the code map.
  Read: common read set; T001-T008 evidence (T005a-T005c included).
  Acceptance: R1-R11 hold with evidence; the full matrix passes; the demo is written for the human.
  Validation: V-DOC, full matrix, V-CI.
  Evidence: pending.
