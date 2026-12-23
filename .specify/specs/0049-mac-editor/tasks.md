# Tasks: 0049 - The scene renderer and the editor on the Mac

Milestone: M48
Feature-ID: F4901
Status: DRAFT

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0052](../../../docs/decisions/ADR-0052-mac-editor-and-image-parity.md) apply throughout.
- M, MG, G and P refer to [validation](plan.md#validation). Always run the state checks and the applicable CI.
- The prototype of research.md is not a base for the code. Keep each evidence line under 800 characters.

## Atomic tasks

- [ ] T001 — Compare golden images with FLIP and its worst tile.
  Weight: heavy
  Host: any
  Depends on: none
  Requirements: spec.md R4; D3
  Scope: An overlay port of FLIP pinned by commit with its notice, private to the CLI. `golden_diff` gains the FLIP mean and worst tile. The JSON report carries both. A unique output folder for runs started together. The exact comparison stays the default for a host's own set.
  Read: research.md "Metal against the Windows references" and "FLIP", tools/aurore_cli/golden.cpp, golden_diff.cpp, tests of the golden command, vcpkg-overlays/metal-cpp.
  Acceptance: The values equal those of NVIDIA's own tool on a committed pair of small images. The research table is confirmed or corrected with NVIDIA's code. The three edited images of the research fail the limit and the nine Metal captures pass. Two runs started together never share a folder.
  Validation: M; CPU tests on both hosts through CI; P.

- [ ] T002 — Build and start the editor on macOS.
  Weight: heavy
  Host: mac
  Depends on: none
  Requirements: spec.md R1
  Scope: Presets and vcpkg feature, the arguments per host, `imgui_platform_mac.cpp`, the settings path, shortcut texts and Cmd+P under capture, `scripts/dev.sh editor` on a temporary copy of Sandbox, macos.md. The Mac CI jobs build the editor.
  Read: plan.md "Design", editor/main.cpp, editor/imgui_platform.hpp, imgui_platform_win32.cpp, user_settings.cpp, menu_bar.cpp, play_input.cpp, engine/platform/mac/include, scripts/dev.ps1, scripts/path_platform.ps1.
  Acceptance: The editor opens the Sandbox, takes mouse, keys, text and the clipboard, keeps its quality and layout after a restart and exits cleanly. Menus show the Mac shortcuts and they work. The Windows arguments keep their Unicode behavior. The added time of a Mac CI job is recorded.
  Validation: M, macos-asan for one start and stop, a live run with validation, P. Windows builds and tests through CI.

- [ ] T003 — Render the viewport at the density of the display.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R2; D4
  Scope: `viewport_layout` with a scale, picking, drops, gizmo, outlines, previews and thumbnails, the View option if approved. A change of display or scale recreates the targets.
  Read: research.md "Findings in the code", editor/viewport_pick.cpp, viewport_panel.cpp, asset_preview.cpp, gizmo.cpp, tests/test_viewport_pick.cpp.
  Acceptance: At 200% a capture has two pixels per unit in each direction. A click on the edge of an object selects what is drawn there, at 100% and 200%. `--render-size` gives the same bytes at both scales. At a scale of 1 nothing changes.
  Validation: M with -L editor, a live run on the Retina display with picks through the UI, P.

- [ ] T004 — Run scenarios and golden images on the Mac.
  Weight: heavy
  Host: mac
  Depends on: T001, T002
  Requirements: spec.md R3, R4; D2
  Scope: The launcher of `host_mac.cpp`, signals and exit codes, the MCP capture image, the reference sets and `update` per host, the MCP registration on a Mac, live-editor-check.md for both hosts, KI-0001.
  Read: tools/aurore_cli/host_win32.cpp, host_mac.cpp, mcp_capture.cpp, golden.cpp, tests/golden/suite.json, tests/test_automation_cli.cpp, .agents/procedures/live-editor-check.md.
  Acceptance: Nine cases pass on the M2 Pro and repeat byte for byte in three runs. At least four faults planted in the renderer or the Metal backend, one of them small and local, fail a case. An editor that crashes gives an error, never a pass. Paths with spaces and accents work.
  Validation: M, MG complete, P with the inventory of both hosts.

- [ ] T005 — Build the renderer's samples on the Mac.
  Weight: light
  Host: mac
  Depends on: none
  Requirements: spec.md R5
  Scope: `lighting_demo`, `volume_demo` and `atmosphere_check` in the Mac build, with the list of shaders the tests walk. `platform_demo` too if it needs no change.
  Read: samples/CMakeLists.txt, tests/CMakeLists.txt (shader directories), tests/platform_cases.json.
  Acceptance: `atmosphere_check` passes, `volume_demo --frames 60` exits 0 and `lighting_demo` shows its lit scene, all without a validation message.
  Validation: M with -L shader_system, the three samples live, P.

- [ ] T006 — Exercise every editor workflow on the Mac.
  Weight: heavy
  Host: mac
  Depends on: T003, T004
  Requirements: spec.md R1, R2
  Scope: A live session, and fixes in the editor's Mac files, the Mac platform or the Metal backend for what it finds. Open and save dialogs, mesh, texture, height map and environment import, sculpting, plants, undo, Play with a captured mouse and a gamepad, shader hot reload, resize, minimize, another display scale, closing with unsaved work.
  Read: docs/setup/toolchain.md "Editor CLI", engine/platform/mac/src, docs/known-issues.md KI-0027.
  Acceptance: A table in plan.md gives each workflow with its result. No validation message and no leak of Metal objects at exit. A defect is fixed or has a known issue with an owner. The human confirms the dialogs and the look.
  Validation: MG for affected cases, macos-asan for the session, the human for file dialogs, P.

- [ ] T007 — Record the Mac's frame times.
  Weight: light
  Host: mac
  Depends on: T004
  Requirements: spec.md R6
  Scope: Release, 1920x1080 and the full density of the viewport, the nine cases: CPU, GPU and the passes with a duration, the cost of recording indirect draws, memory. A page in docs/performance. No optimization.
  Read: docs/performance (one existing baseline), engine/rhi/metal/src/metal_timings*, research.md "Not known yet".
  Acceptance: Medians and spread of repeated runs, the method and the commands. The page names the two largest costs for M49 and says whether D4's default holds 60 frames per second.
  Validation: Two series agree within the reported spread; P.

- [ ] T008 — Prove the Windows editor unchanged.
  Weight: light
  Host: windows
  Depends on: T006
  Requirements: spec.md R4
  Scope: The full golden suite and a live session of the editor: arguments with accents, settings, shortcuts, picking, dialogs, Play capture. Fixes for what M48 broke.
  Read: plan.md "Risks", .agents/procedures/live-editor-check.md.
  Acceptance: Nine cases with zero changed pixels. The hidden [gpu] cases pass. The live session shows no difference. The FLIP values of the Mac set against the Windows set equal those computed on the Mac.
  Validation: G complete, the hidden [gpu] cases on the RX 7900 XTX, P.

- [ ] T009 — Converge M48.
  Weight: heavy
  Host: mac
  Depends on: T005, T007, T008
  Requirements: spec.md R1 to R6
  Scope: Code versus spec, plan, ADR and tasks. Update the architecture page, code map, macos.md, features, known issues and debt. State what M49 needs. Run the demo.
  Read: spec.md, plan.md, ADR-0052, docs/architecture/overview.md.
  Acceptance: Every requirement has evidence, accepted differences are listed, and the human demo of plan.md runs from its commands.
  Validation: MG complete on the final code, the full CI matrix, P.
