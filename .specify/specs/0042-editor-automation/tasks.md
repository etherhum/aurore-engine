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

- [x] T001 — Give every entity a persistent GUID saved in scene schema v6.
  Weight: heavy
  Depends on: 0041:T008
  Requirements: spec.md R1; ADR-0040 Decision 4; ADR-0009.
  Scope: an `EntityGuid` component created with every entity; scene save/load and the v1-v5 migration; undo, redo and duplicate; a lookup from GUID to entity.
  Read: common read set; `engine/scene` (serialization, `scene_migration.hpp`); `editor/edit_history.hpp` entity records; `editor/entity_ops.*`.
  Acceptance: GUIDs survive save, load, undo and redo; duplicates get new ones; v1-v5 scenes load with generated GUIDs and save as v6; tests cover each case.
  Validation: V-CPU (scene and editor labels), V-LIVE (save, reload, undo), V-CI.
  Evidence: 2026-12-13 Windows, d6e877e, scripts/dev.ps1 configure/build msvc-debug. test -Label '^(ecs|scene|editor)$' 771/771, then all 1275/1275 because Registry::create affects every caller. Changed-file clang-format passed. Tests in test_registry, test_scene_migration, test_scene_save_load, test_editor_edit_history and test_editor_play_session cover lookup, recycling, v1-v5 migration, invalid identities, round trips, subtree duplication, undo/redo and Play. Six Sandbox scenes and their generators use stable GUIDs.
  - RX 7900 XTX, scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach on a temp copy. Create Entity, Save, Undo, Redo, Save, Load, Save, Escape. All three saves had version 6, 39 entities, new GUID 76cf615e57ce02d4 and SHA-256 564C91F86FC73E903D1CAB97E27A847462DA41B4650F066618657056B978EE8F. %TEMP%/aurore-live-20261213-164302/editor.log showed validation=true, two reloads, three saves and "Editor exiting cleanly", no errors, warnings or VUIDs.
  PR: [#271](https://github.com/etherhum/aurore-engine-archive/pull/271) (sole owned PR).

- [x] T002 — Read and set components as JSON through undoable commands.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2.
  Scope: `entity.get` and `entity.set` registry commands on the component serialization, one history step per set; errors for unknown entities, components or invalid JSON.
  Read: common read set; `engine/scene/include/aurore/scene/component_serialization.hpp`; the history's record calls.
  Acceptance: get returns every component of a GUID as JSON; set changes one component, undo restores it; invalid input leaves the scene untouched with an error result.
  Validation: V-CPU, V-LIVE (set a light's colour, undo), V-CI.
  Evidence: 2026-12-13, 886e92a, Windows msvc-debug. scripts/dev.ps1 configure, build, test -Label '^(scene|editor)$' (739/739), full test (1285/1285 for shared history changes). aurore_tests.exe "[commands][entity]" passed 280 assertions in 7 cases (tests/test_entity_commands.cpp and tests/test_entity_data_commands.cpp). clang-format clean.
  Evidence: 886e92a with temporary frame calls to run_command (removed before final build), scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json on a temp Sandbox, RX 7900 XTX, Vulkan validation on. Sun 5354415200000021 at frames 120/240/360 after entity.get, entity.set Light.color, edit.undo: [1,1,1] -> [0.25,0.5,1] -> [1,1,1], intensity 100000 throughout, undo depth 0/1/0. Clean exit, zero validation issues (%TEMP%/aurore-live-20261213-170126/editor.log).
  Evidence: Windows, 6a3505f plus this PR's Transform length guard. Reproduced the ASan crash on a two-coordinate position before the fix. clang-asan aurore_tests.exe "[commands][entity]" now passes 292 assertions including short position, rotation and scale (tests/test_entity_commands.cpp). Full ctest --test-dir build/clang-asan -j 6 and scripts/dev.ps1 test (msvc-debug) each passed 1285/1285.
  PR: [#272](https://github.com/etherhum/aurore-engine-archive/pull/272) (sole owned PR).

- [x] T003 — Serve the command registry on a current-user named pipe.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3; ADR-0040 Decision 1.
  Scope: a pipe server thread (current-user DACL, bounded messages, JSON-RPC 2.0 framing); a queue drained once per frame in `EditorApp`; replies with frame numbers; captures after the frame finishes; `--automation` on by default with `--no-automation` to disable.
  Read: common read set; `editor/editor_app.*`; the registry.
  Acceptance: a test client runs commands and receives results with frame numbers; another user's process is refused; malformed and oversized requests get errors and leave the editor running.
  Validation: V-CPU (framing and queue tests), V-LIVE (a client drives the editor), V-CI.
  Evidence: 2026-12-13, 5742567, Windows. scripts/dev.ps1 configure, build, test -Label editor (543/543), full test (1294/1294, shared registry). clang-asan ctest -L editor 543/543 for worker lifetime and message bounds. tests/test_automation_rpc.cpp and tests/test_automation_pipe.cpp cover framing, frame dispatch, deferred capture with a test handler, skipped frames, reconnect and cancellation. clang-format clean.
  Evidence: 5742567 msvc-debug, scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach, PowerShell client (plan.md demo). 25 commands at frame 1, malformed and oversized lines returned -32700 and -32000. Sun colour [1,1,1] at frame 7, [0.25,0.5,1] at 9 after entity.set, white again at 11 after edit.undo. file.quit replied at 12. Vulkan validation=true, no validation issues, "Editor exiting cleanly" (%TEMP%/aurore-live-20261213-222030/editor.log). Demo reconnected and quit at frame 2 (222406).
  Evidence: 5742567 Windows msvc-debug, live pipe DACL test found exactly one allow ACE matching TokenUser. Separate PowerShell client opening the editor pipe under ImpersonateAnonymousToken got ERROR_ACCESS_DENIED (5), then connected as the current user. Tested a different Windows identity without a second interactive login. --no-automation connection timed out. Both sessions exited cleanly with validation on (%TEMP%/aurore-live-20261213-222142/editor.log and 222240/editor.log).
  PR: [#273](https://github.com/etherhum/aurore-engine-archive/pull/273) (sole owned PR).

- [x] T004 — Add the `aurore` command-line tool.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4; ADR-0040 Decision 2.
  Scope: `tools/aurore_cli` (target `aurore`): subcommands scene, entity, camera, play, capture, logs, wait-frames, run; compact JSON output; exit codes; docs in `docs/setup/toolchain.md`.
  Read: common read set; the endpoint protocol from T003.
  Acceptance: from PowerShell, `aurore scene new`, `aurore entity create`, `aurore camera frame` and `aurore play step` work on a running editor. Errors print JSON and exit non-zero. Fixture tests cover parsing, output and `aurore capture` against a simulated editor.
  Validation: V-CPU, V-LIVE (the four commands above), V-CI. Human approval in the T004 session, 2026-12-13: keep ADR-0041 order, test capture with a fake endpoint here and the real CLI PNG in T005b.
  Evidence: 2026-12-13, f3e0007, Windows msvc-debug. scripts/dev.ps1 configure, build, test -Label editor (555/555) and full test (1306/1306 for shared registry changes). clang-asan editor 555/555 for client lifetime and JSON. aurore_tests.exe "[cli]" 485 assertions in 7 cases on both presets including capture_view path and simulated reply (tests/test_aurore_cli.cpp). clang-format clean.
  Evidence: f3e0007 Windows msvc-debug, docs/setup/toolchain.md PowerShell demo on a temporary Sandbox. scene new frame 2, entity create GUID 8a5cb349ac29c051, camera frame 4, play start/pause/step/stop 7–10 ("Stepped one tick"), file.quit 11. Vulkan validation=true, clean log and exit (%TEMP%/aurore-live-20261213-224001/editor.log).
  Evidence: f3e0007, second PowerShell scenario (sky_scene.json, %TEMP%/aurore-live-20261213-223751/editor.log). Verified GUID lookup, Transform edit, delete/undo, camera set, Unicode save/reload, wait-frames 3, 189 log lines, automatic PID discovery and 31 commands. Compact JSON, exits 0 success, 1 refused step or unknown capture_view (expected warning, no file), 2 malformed JSON, 3 no editor. Live PNG remains T005b.
  PR: [#274](https://github.com/etherhum/aurore-engine-archive/pull/274) (sole owned PR).

- [x] T005 — Serve the tool over MCP for any MCP agent.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R5.
  Scope: `aurore mcp` (stdio JSON-RPC: `initialize`, `tools/list`, `tools/call`, image content for captures); tools from the registry schemas; a project `.mcp.json`.
  Read: common read set; the MCP transport and tools pages ([research](../0041-agent-harness/research.md)).
  Acceptance: an MCP client (Claude Code, Codex or opencode) lists the Aurore tools and uses them to create and frame an entity. Framing fixtures verify the spec's message shapes and the MCP image response using a PNG fixture.
  Validation: V-CPU (framing and PNG fixtures), V-LIVE (agent session creating and framing an entity), V-CI. Human approval in the T005 session, 2026-12-14: keep ADR-0041 order and test the live MCP viewport image in T005b.
  Evidence: 2026-12-14, Windows 67e0a22, scripts/dev.ps1 configure, build, test -Label editor (564/564) and full test (1317/1317 for shared CLI changes). clang-asan editor 564/564 after removing nested exception throws in invalid JSON handling. aurore_tests.exe "[mcp],[cli]" passed 668 assertions in 18 cases on both presets. tests/test_mcp_stdio.cpp covers framing and handshake. tests/test_mcp_tools.cpp verifies the exact base64 image/png content from tests/mcp_png.hpp through stdio, with a simulated capture command. clang-format clean.
  Evidence: 67e0a22 Windows msvc-debug, scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach on temporary Sandbox. Ephemeral Codex 0.177.4 app-server thread, aurore mcp, mcpServerStatus/list (32 tools) and mcpServer/tool/call: create_empty_entity frame 18 GUID 83894c26c54af23b, camera_frame 19 ("Frame selected entity 38:0", distance 2.300), wait_frames 22, entity_get 23 returned Transform and matching GUID. Vulkan validation=true, clean log and exit (%TEMP%/aurore-live-20261214-101803/editor.log). See docs/setup/toolchain.md#editor-mcp-bridge. Live image stays in T005b.
  PR: [#275](https://github.com/etherhum/aurore-engine-archive/pull/275) (sole owned PR).

- [x] T005a — Make frames reproducible: an injectable clock, a fixed step and an explicit render size.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R9 (moved from 0041 R5 by ADR-0041).
  Scope: a scene-clock interface used for sky time, fog drift, wind and the Play tick source; a fixed-step mode; the viewport render size settable independently of the panel.
  Read: common read set; `editor/editor_app.cpp` (`scene_clock_start_`, `editor_seconds()`), `editor/play_session.hpp:252` and their callers; the viewport target creation.
  Acceptance: with a fixed clock and size, two runs of the same scene produce identical frame inputs (tested on CPU); the interactive editor still uses wall time.
  Validation: V-CPU, V-LIVE (fog and grass still animate; fixed mode freezes them), V-CI.
  Evidence: 2026-12-14 Windows msvc-debug 9547ed7, scripts/dev.ps1 configure, build, test -Label '^(editor|simulation)$' (642/642), full test (1327/1327 for shared TickClock), clang-format clean. tests/test_scene_clock.cpp matches 120 CPU samples across two vegetation loads with different wall deltas and panels. The approved double delta restores 3 ticks after five 10 ms frames (2 before). tests/test_editor_viewport_pick.cpp checks mapping and margins.
  Evidence: Windows msvc-debug working tree before 9547ed7 and the Play precision fix, scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json -Detach, temporary Renderer focus and parameter logging removed before commit. At Renderer frames 30 and 90 (567720 grass cells, fog volume bound), wind time 26.56966 to 27.04024 and fog X 1.66060 to 1.69001 by default. At -RenderSize 960x540 both stayed zero with -FixedStep 0 and advanced from 0.5 to 1.4375 and 0.03125 to 0.08984375 with -FixedStep 0.015625. %TEMP%/aurore-live-20261214-{170455,170524,170552}/editor.log, validation=true, no validation messages, three glTF extension warnings per import. Measures inputs, not pixel equality.
  Evidence: Windows msvc-debug 9547ed7, scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -FixedStep 0.01 -RenderSize 960x540 -Detach. CLI play start, wait-frames 10, play pause, step, stop and run file.quit succeeded. 15 frames at 10.000 ms, 10 ticks including manual step, validation=true and clean exit (%TEMP%/aurore-live-20261214-170702/editor.log). Demo in docs/setup/toolchain.md#reproducible-editor-frames.
  PR: [#276](https://github.com/etherhum/aurore-engine-archive/pull/276) (sole owned PR).

- [x] T005b — Capture the viewport's colour image to PNG.
  Weight: heavy
  Depends on: T005a
  Requirements: spec.md R10 (moved from 0041 R6 by ADR-0041); ADR-0017 (readback precedent).
  Scope: `rhi::Device::read_image_rgba8_sync` (region, bounded, outside recording) in the API, the Vulkan backend and the test devices; PNG writing through `stb_image_write`; a `capture_view` command with an output path (R10 and T003).
  Read: common read set; `engine/rhi/include/aurore/rhi/device.hpp` (readback section); the Vulkan readback implementation; `tests/null_device.hpp`, `tests/counting_device.hpp`.
  Acceptance: the command writes a PNG of the final viewport image at the render size; colours match the screen on a known scene; invalid input returns an error result, not a crash.
  Validation: V-CPU, V-LIVE (run `aurore capture` on a real editor and compare its PNG with the screen, deferred from T004 by human approval on 2026-12-13. Verify a real viewport capture returned as MCP image content, deferred from T005 by human approval on 2026-12-14), clang-asan locally, V-CI.
  Evidence: 2026-12-14 Windows 06ca0cf, scripts/dev.ps1 configure, build and test (msvc-debug 1335/1335 for shared Device changes). CTest -L '^(editor|rhi)$' 770/770 on msvc-debug and clang-asan, aurore_tests.exe "[readback],[view_png],[capture],[cli],[mcp]" 722 assertions in 26 cases on both. tests/test_vulkan_readback.cpp covers region bounds, tests/test_view_png.cpp checks decoded bytes and file errors, tests/test_session_commands.cpp checks dispatch. clang-format clean.
  Evidence: 06ca0cf Windows msvc-debug, scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -FixedStep 0 -Detach, temporary Sandbox. aurore --pid 14908 capture "ciel été.png" at frame 556. Matched the native 1218x564 image against the visible editor window via System.Drawing CopyFromScreen at offset (366,77). All 686952 pixels matched RGB exactly, 31324 colours, mean channel error 0. Vulkan validation=true, readback payload_bytes=2747808, clean exit (%TEMP%/aurore-live-20261214-172821/editor.log). Completes T004 live check.
  Evidence: 06ca0cf same setup with -RenderSize 1920x1080, PID 11828, CLI frame 621. Ephemeral Codex app-server thread listed 33 tools and invoked aurore mcp capture_view with no arguments at frame 725. Decoded image/png matched all 3171584 bytes of the CLI PNG. Duplicate path refused, .txt and NUL.png returned -32602, next capture succeeded at 1279. Vulkan validation=true, no validation messages, only two expected path warnings, clean exit (%TEMP%/aurore-live-20261214-172829/editor.log). Completes T005 live check. Demo in docs/setup/toolchain.md#viewport-capture.
  Evidence: Windows 8ef30fe plus editor/view_png.cpp blob f68ba60. clang-tidy -p build/clang-analysis editor/view_png.cpp reproduced the stb first-pixel ArrayBound diagnostic before the explicit stride check and passed afterward. Repeated the suites above with identical counts and both live checks. CLI frame 108 matched all screen RGB values, 1080p CLI frame 148 matched MCP frame 282 byte for byte, invalid paths refused and frame 858 succeeded. No validation messages (%TEMP%/aurore-live-20261214-{173921,173931}/editor.log).
  PR: [#277](https://github.com/etherhum/aurore-engine-archive/pull/277) (sole owned PR).

- [x] T005c — Measure each scene-renderer pass on the GPU and label it.
  Weight: heavy
  Depends on: T005b
  Requirements: spec.md R11 (moved from 0041 R7 by ADR-0041).
  Scope: timestamp queries and debug labels on `CommandList` (API, Vulkan, test devices); the scene renderer's passes wrapped; per-pass GPU milliseconds in the Renderer tab.
  Read: common read set; `engine/rhi/include/aurore/rhi/command_list.hpp`; `engine/scene_renderer/src/scene_renderer.cpp` pass entry points (ranges).
  Acceptance: the Renderer tab lists each pass with its GPU time; RenderDoc shows the labels; unsupported timestamps show "n/a".
  Validation: V-CPU, V-LIVE (Renderer tab, a RenderDoc capture), clang-asan locally, V-CI.
  Evidence: 2026-12-15 Windows db764e1, scripts/dev.ps1 configure, build and test (msvc-debug 1339/1339 for shared RHI changes). CTest -L '^(editor|rhi|scene_renderer)$' 806/806 on msvc-debug and clang-asan, aurore_tests.exe "[gpu_timestamps],[gpu_timing],[scene_renderer]" 50942 assertions in 115 cases on each. tests/test_gpu_timestamps.cpp covers counter wrap, tests/test_editor_gpu_timing.cpp covers n/a vs zero and previews, tests/test_scene_renderer_frame.cpp covers pass order and balance. clang-format and focused clang-tidy clean.
  Evidence: db764e1 Windows msvc-debug Radeon RX 7900 XTX, scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json -FixedStep 0 -RenderSize 960x540 -Detach. Renderer showed 13 rows from Vegetation culling to Post, including four shadow cascades. Observed Scene HDR 1.246 ms, Post 0.012 ms (single sample). validation=true, no validation messages, three glTF extension warnings, clean exit (%TEMP%/aurore-live-20261215-083023/editor.log). Demo in docs/setup/toolchain.md#gpu-pass-timings.
  Evidence: db764e1 same scene and options, RenderDoc 1.45 F12. Default capture logged swapchain and overlay validation errors (082829). Retested with VK_ADD_IMPLICIT_LAYER_PATH pointing to a temporary manifest for the installed SDK 1.4.357 validation DLL above RenderDoc, --opt-api-validation-unmute. Clean validation through exit in %TEMP%/aurore-live-20261215-083110/editor.log. renderdoccmd convert -c xml on timing_frame2293.rdc in that directory matched all 13 Renderer labels in order, 13 matching ends and two vkCmdWriteTimestamp2 per range. SHA256 9D7C4AB9B6FAC4867BE7505241ECF5945727338F0128140C5CC5F08D856DCC7A.
  PR: [#278](https://github.com/etherhum/aurore-engine-archive/pull/278) (sole owned PR).

- [x] T006 — Replay a scenario without a visible window.
  Weight: heavy
  Depends on: T005c
  Requirements: spec.md R6; ADR-0040 Decision 5.
  Scope: `--scenario <file> --out <dir>` in the editor (hidden window, fixed size and step, commands stamped by frame, Play input, PNG frames, log); `aurore scenario run`; a scenario file format documented beside the tool.
  Read: common read set; `editor/editor_app.*`; the clock and capture from 0041.
  Acceptance: the same scenario run twice gives identical PNGs on this PC; a failing command stops the run with an error and a log.
  Validation: V-CPU, V-LIVE (two runs compared byte for byte), V-CI.
  Evidence: 2026-12-16 Windows da09f48, scripts/dev.ps1 configure and build msvc-debug. CTest -L 'editor|platform|cli' 617/617, aurore_tests.exe '[cli],[scenario]' 503 assertions in 8 cases. Changed C++ files passed clang-format. See tests/test_editor_args.cpp for sparse inputs, jump edges, format and argument checks.
  Evidence: da09f48 msvc-debug RX 7900 XTX, tools/aurore_cli/README.md demo on temporary Sandbox character_course.json, runs A and B in %TEMP%/Aurore Replay 9d768c2a-762a-4f68-9091-edef887558af. Both editor.log files show validation=true, 14 Play bodies, captures and stop, no warnings or errors. SequenceEqual matched frames 2 and 12 byte for byte (1973453 and 1974639 bytes). Scenario with bad.command at 0 and capture at 1 returned 1, bad.json.out/editor.log reports Frame 0 unknown command, no PNG or validation messages.
  Evidence: Windows 2eb195d, explicit zeroed device fields for Clang's missing-designated-field-initializers diagnostic. Rebuilt msvc-debug and repeated the 503 assertions, replay runs C and D and bad.json --out failed in the same directory. Both PNG pairs matched A byte for byte, clean Vulkan validation, exit codes 0, 0 and 1 with only the expected bad.command diagnostics.
  PR: [#279](https://github.com/etherhum/aurore-engine-archive/pull/279) (sole owned PR).

- [x] T007 — Compare scenario frames with 1080p reference images.
  Weight: heavy
  Depends on: T006
  Requirements: spec.md R7; ADR-0040 Decision 3.
  Scope: Numerical pixel comparison (2026-12-16 amendment to ADR-0040 Decision 3); Git LFS for `tests/golden/**/*.png` and LFS checkout in CI; 8-12 canonical scenes; `aurore golden compare|update` with per-scene thresholds and error maps.
  Read: common read set; [research](../0041-agent-harness/research.md) "Reference images"; the scene samples in `projects/Sandbox`.
  Acceptance: the suite passes on this PC; a deliberate shading change fails it with an error map naming the scene; `update` rewrites references only on request.
  Validation: V-CPU, V-LIVE (pass and forced fail), V-CI.
  Evidence: 2026-12-16 Windows 89daf29 msvc-debug, scripts/dev.ps1 configure and build, ctest -L editor 585/585, aurore_tests.exe '[cli],[scenario]' 568 assertions in 10 cases including threshold boundaries and LFS headers. clang-format clean, git lfs fsck OK. Numerical comparison approved in the T007 discussion ("ok go"), ADR-0040 Decision 3 amended. Demo and forced failure in tools/aurore_cli/README.md.
  Evidence: 89daf29 Windows Debug RX 7900 XTX, aurore golden update build/golden-17974608636075232 then golden compare runs 17974609396870214 and 17974611031394069 matched 8/8 at zero RGB error. Isolated noon Light intensity 25000 gave exit 1, 2072884 changed pixels, peak 96, seven passes and build/forced-6143618b-fcff-4d31-9df5-e9887aeb92e9/build/golden-17974610388482941/noon/difference.png. Ordinary scenario run replay.json exited 0 with two PNGs. All 33 editor.log files show validation=true and clean teardown, no Vulkan diagnostics, three known glTF extension warnings per vegetation run.
  Evidence: Windows d69ddb6 with the explicit CI checkout step. Reproduced the 130-byte clusters.png pointer in a temporary local clone with GIT_LFS_SKIP_SMUDGE=1. After git lfs fetch origin HEAD, git lfs checkout "tests/golden/*.png" materialized all 8 objects (18 MB), clusters.png 84296 bytes. The CPU fixture checks the PNG headers in the matrix.
  PR: [#280](https://github.com/etherhum/aurore-engine-archive/pull/280) (sole owned PR).

- [x] T008 — Run local visual checks by impact during `/next`.
  Weight: heavy
  Depends on: T007
  Requirements: spec.md R8; ADR-0040 Decision 7.
  Scope: `aurore golden compare --scene <name>`, local `/next` checks by impact and at milestone convergence, `live-editor-check` using `aurore`. Service probe and CI rendering deferred by the 2026-12-17 amendment.
  Read: common read set; `scripts/setup_ci_runner.ps1`; `docs/setup/self-hosted-runner.md`; `.claude/skills/live-editor-check/SKILL.md`.
  Acceptance: a selected scene runs alone, invalid selection and visual differences fail, unfiltered comparison still covers the suite. `/next` requires local evidence before PR and the full suite at milestone convergence. Update KI-0001.
  Validation: V-CPU, V-LIVE (selected pass, mismatch, full suite), V-DOC, V-CI.
  Evidence: 2026-12-17 Windows 478c445, scripts/dev.ps1 configure and build msvc-debug, ctest -L editor 586/586 and aurore_tests.exe '[cli],[scenario]' 578 assertions in 11 cases. clang-format, workflow Markdown targets and project state clean. Human approval in T008 discussion ("ok") for local checks by impact, full suite at convergence and deferral of CI GPU work. See ADR-0040 Decision 7 and .agents/procedures/live-editor-check.md.
  Evidence: 478c445 Debug RX 7900 XTX, golden compare --scene grass ran only grass with zero error (build/golden-17974623098603926). Unknown scene and filtered update both exited 2 before creating output. T007 forced copy --scene noon exited 1 with only noon, 2072884 changed pixels and golden-17974623388099417/noon/difference.png. Unfiltered golden compare passed 8/8 (build/golden-17974623428883231). All ten logs validation=true through teardown, no Vulkan diagnostics, three known glTF warnings per vegetation run.
  Evidence: 478c445 same host, live-editor-check sky_scene.json on a temporary Sandbox, aurore --pid 12112 wait-frames 2, capture, logs, run file.quit succeeded at frames 447, 450 (1218x564), 456 and 462. Clean validation in %TEMP%/aurore-live-20261217-000702/editor.log.
  PR: [#281](https://github.com/etherhum/aurore-engine-archive/pull/281) (sole owned PR).

- [x] T009 — Converge M41 and give the human demo.
  Weight: heavy
  Depends on: T008
  Requirements: spec.md exit criteria; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; the full-matrix run on the converging head; docs and the code map.
  Read: common read set; T001-T008 evidence (T005a-T005c included).
  Acceptance: R1-R11 hold with evidence; the full matrix passes; the demo is written for the human.
  Validation: V-DOC, full matrix, V-CI.
  Evidence: 2026-12-17 Windows 82347af, plan.md#M41-convergence and #human-demo. Checked R1-R11 against code, tests, T001-T008 evidence including T005a-c and amended ADR-0040. No open gaps. T005/T005b document Codex agent calls and T005c the RenderDoc ranges. PowerShell parsed all six plan examples. Checked local links, generated state and code map. Require a full CI dispatch on the publication head before Ready, verified on GitHub alongside the PR gate.
  Evidence: 82347af msvc-debug RX 7900 XTX, scripts/dev.ps1 configure and build, live-editor-check sky_scene.json. CLI created and framed a GUID, entity get returned Transform. MCP stdio listed 33 tools and created entity 061f62af1bc89b2d. Second session --fixed-step 0, CLI capture frame 492 and MCP capture_view frame 501 matched all 1087174 PNG bytes (1218x564). Clean Vulkan validation and shutdown in %TEMP%/aurore-live-20261217-111714 and 111745/editor.log.
  Evidence: same build, scenario run tools/aurore_cli/replay.json on character_course wrote frames 2 and 12 under %TEMP%/01a28380-e1df-78e5-9507-8fc700bf7d37/run. golden compare matched 8/8 at zero RGB error in build/golden-17975025657778097. Isolated noon sun intensity 25000 gave exit 1, 2072884 changed pixels and %TEMP%/01a28380-ef02-7c1b-8aee-5b03f180a478/build/golden-17975025953390888/noon/difference.png. All ten editor.log files showed validation=true and clean teardown, no Vulkan messages, three known glTF warnings per vegetation run.
  PR: [#282](https://github.com/etherhum/aurore-engine-archive/pull/282) (sole owned PR).
