# Spec: 0042 - Editor automation: the `aurore` tool, MCP, scenario replay and reference images (M41 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: the human's decision batch for the agent-tooling objective, ADR-0040; prepared by 0040:T005 `/objective`)

## Purpose and ownership

Let scripts and agents drive the running editor, replay scenarios without a human and compare frames with 1080p reference images. Builds on M40 ([0041](../0041-agent-harness/spec.md)), which supplies the editor library, `EditorApp`, the command registry and scene and logging flags.

[MILESTONES](../../../MILESTONES.md) owns stage order; [FEATURES](../../../FEATURES.md) owns F4201. This spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state. [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) owns the design; the objective and its decision batch are recorded in [0041's spec](../0041-agent-harness/spec.md#objective-and-decision-batch).

## Requirements

- **R1, persistent entity GUID:** every entity gets a 64-bit GUID on creation; it is saved and loaded (scene schema v6, v1-v5 migrated on load), kept through undo and redo, new on duplicate; automation and scenarios address entities by it (ED-5, ADR-0040 Decision 4).
- **R2, component get/set as JSON:** a command reads an entity's components as JSON and another sets one component from JSON, reusing the component serialization and recording one undoable history step (ED-2).
- **R3, local automation endpoint:** the editor serves the command registry on a named pipe admitted to the current user only; requests queue on a server thread and run at one fixed point per frame; replies carry the frame number; captures reply after the frame is finished (ADR-0040 Decision 1).
- **R4, the `aurore` tool:** a C++ executable whose subcommands call the endpoint and print compact JSON: scene new/load/save, entity query/get/set/create/delete, camera set/frame, play start/pause/step/stop, capture, logs, wait-frames, run any registered command (ADR-0040 Decision 2).
- **R5, MCP bridge:** `aurore mcp` serves MCP over stdio (`initialize`, `tools/list`, `tools/call`; captures as image content); its tools mirror R4; a project `.mcp.json` registers it for Claude Code.
- **R6, scenario replay:** `--scenario <file> --out <dir>` runs the editor with a hidden window, a fixed render size, the injected clock and fixed step, scripted commands and Play input, and writes PNG frames and a log; `aurore scenario run` wraps it (ADR-0040 Decision 5).
- **R7, reference images:** Numerical pixel comparison checks scenario frames with 1920x1080 reference PNGs stored with Git LFS, with per-scene thresholds and an error map on failure; `aurore golden compare|update` runs and re-baselines 8-12 canonical scenes (noon and sunset sky, height fog with point lights, terrain with grass and shadows, masked foliage, debug views) (ADR-0040 Decision 3).
- **R8, local unattended runs:** the agent runs relevant scenes locally by visual impact before PR, records evidence and runs the full suite at milestone convergence. GPU execution in CI is deferred (ADR-0040 Decision 7 amended 2026-12-17).
- **R9, deterministic frames:** the scene clock (sky time, fog drift, wind) and the Play step come from an injectable clock; a fixed-step mode advances them by exact deltas; the viewport can render at an explicit size independent of the panel (ED-3).
- **R10, colour capture:** the RHI reads back a colour image region synchronously (bounded, outside frame recording, like ADR-0017's texel readback); the editor writes the viewport's final image to PNG through a `capture_view` command (ED-4).
- **R11, GPU timings:** each scene-renderer pass records GPU timestamps and a debug label; the Renderer tab shows per-pass GPU milliseconds, and RenderDoc shows the pass names (RND-6).

## Architecture approval boundary

- **Approved (ADR-0040, 2026-12-12):** R1-R8, and R9-R11 (moved from 0041 R5-R7 by ADR-0041, 2026-12-13, with the additive RHI APIs and the stb PNG writer ADR-0040 approved), including scene schema v6, the named-pipe endpoint (current user only, no network), Git LFS for the references and numerical comparison (2026-12-16 amendment defers FLIP).
- **Needs the human:** an interactive-session CI runner (a trust-boundary change), any network listener, or a dependency beyond ADR-0040.

## Bounded non-goals

- No macOS endpoint (M46) and no Metal comparison (M47-M49).
- No UI redesign (M50).

## Feature exit criteria

- R1-R11 are delivered with behavioral tests and live checks.
- `live-editor-check` uses the `aurore` tool instead of reading stdout by hand.
- M41 converges with the human demo: drive the editor from PowerShell and from an MCP agent (Claude Code, Codex or opencode), replay a scenario, and see a reference comparison pass and fail.
