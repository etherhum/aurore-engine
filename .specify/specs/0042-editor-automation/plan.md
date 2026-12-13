# Plan: 0042 - Editor automation (M41 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Authority and starting boundary

- [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) owns the design; the research is [0041's research.md](../0041-agent-harness/research.md).
- Starts after M40 (0041:T008): commands exist in a registry, frames are deterministic, the viewport can be captured.

## Order and slices

1. T001 GUID first: the endpoint, scenarios and references all address entities by it. Schema v6 follows ADR-0009's migration rules (`scene_migration.hpp`).
2. T002 component JSON get/set as registry commands with one history step each.
3. T003 endpoint: a named pipe with a current-user DACL, a server thread that only parses and queues, a drain point in `EditorApp`'s frame, frame numbers in replies.
4. T004 `tools/aurore_cli` (target `aurore`): argument parsing, the pipe client, compact JSON output, exit codes.
5. T005 `aurore mcp`: JSON-RPC 2.0 over stdio, the MCP subset, tools generated from the registry's schemas, `.mcp.json`.
6. T006 scenario mode in the editor (hidden window, fixed size and step, scripted command list with frame stamps, PNG frames, log) and `aurore scenario run`.
7. T007 FLIP (pinned release; vcpkg port if one exists, otherwise vendored header with its license), Git LFS (`.gitattributes` for `tests/golden/**/*.png`, CI checkout with LFS), the canonical scenes, `aurore golden compare|update`.
8. T008 unattended runs: measure offscreen Vulkan under the runner service; add a CI job if it renders, otherwise a `/next` validation step; update `live-editor-check`.
9. T009 converges M41.

## Validation protocols

- **V-CPU:** msvc-debug configure and build; `ctest -L editor` and the touched labels; fixture tests for the CLI and the MCP framing with a fake endpoint.
- **V-LIVE:** the real editor driven through `aurore` on a temp copy of `projects/Sandbox`; Vulkan validation clean.
- **V-CI:** the per-PR gate; the full matrix before convergence (T009).

## Risks

- The pipe is a new local trust surface: current-user DACL only, bounded message size, no command that runs shell code.
- MCP revisions move fast: keep to `initialize`, `tools/list`, `tools/call` and image content; test the framing against the spec's examples.
- Reference images drift with drivers: FLIP thresholds per scene, an explicit `golden update` with review, never automatic re-baselining.
- Git LFS needs the extension on every clone (Git for Windows ships it; the Mac needs `brew install git-lfs`).

## Moved from 0041 (ADR-0041, 2026-12-13)

These slices run after T005 (the MCP bridge) and before T006 (scenario replay), which needs them:

- T005a determinism: a `SceneClock` interface injected where `editor_app.cpp` (`scene_clock_start_`) and `play_session.hpp:252` read `steady_clock`; an explicit render size for the viewport target.
- T005b capture: `Device::read_image_rgba8_sync` (Vulkan: copy to a host-visible buffer under a private fence), the null and counting test devices, `stb_image_write` PNG output, the `capture_view` command.
- T005c GPU timings: a timestamp query pool per frame in flight, `begin_label`/`end_label` on `CommandList`, the scene renderer's passes wrapped, results shown in the Renderer tab one frame late.
