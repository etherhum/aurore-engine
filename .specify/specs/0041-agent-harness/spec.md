# Spec: 0041 - Agent harness: a testable, deterministic, capturable editor (M40 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: the human's decision batch for the agent-tooling objective, ADR-0040; prepared by 0040:T005 `/objective`)

## Purpose and ownership

Make the editor reachable and reproducible from code: its logic in a library, its state in one object, every action a named command, deterministic frames, colour captures and GPU timings. M41 ([0042](../0042-editor-automation/spec.md)) builds the automation endpoint, the `aurore` tool, scenario replay and reference images on top.

[ROADMAP](../../../ROADMAP.md) owns the program order; [MILESTONES](../../../MILESTONES.md) owns stage order; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F4101. This spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state. [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) owns the design.

## Objective and decision batch

- **Objective (program request, [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) Decision 1.2):** tools that cut Claude's test time and context use, for example an agent-compatible editor whose menus and cameras scripts can reach.
- **Restated:** an agent drives the real editor (scene, entities, camera, Play, captures, logs) through stable commands, replays a scenario headlessly and compares its frames with reference images, without a human at the screen.
- **Research:** [research.md](research.md) (shared with 0042).
- **Out of scope:** the editor UI redesign (M50), the macOS endpoint (M46), cross-backend parity (M47-M49).

### Decisions

| ID | Question | Recommendation | Answer (verbatim, 2026-12-12) |
|---|---|---|---|
| D1 | How the agent drives the editor, bridge language | Local endpoint plus a C++ bridge | "a toi de voir le plus adapté. egalement je me demandais si cetait pas mieux de faire ou rajouter un cli (aurore-cli) ..." → one C++ `aurore` tool with an `mcp` mode |
| D2 | Reference-image metric and storage | In-house metric, plain Git | "a toi de voir ... 640x460 me parrait petit pour comparer" → FLIP; then "1080p, Git LFS (Recommandé)" |
| D3 | Stable entity identity | Persistent GUID, scene v6 | "GUID persistant, scène v6 (Recommandé)" |
| D4 | The rest of ADR-0040 | Approve | "Approuver le reste (Recommandé)" |

### Bundle

- **ADR:** ADR-0040 (ACCEPTED 2026-12-12).
- **Milestones:** M40 (this feature, F4101), then M41 ([0042](../0042-editor-automation/spec.md), F4201).
- **First task for `/next`:** 0041:T001.
- **Still needs the human:** the human demos at the end of M40 and M41; live editor checks run by the agent (`live-editor-check`).

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two failed diagnosis-and-fix cycles.

## Requirements

- **R1, editor library:** the editor's ImGui-free logic builds once as `aurore_editor_core`, linked by `aurore_editor` and `aurore_tests`; the tests stop compiling editor sources themselves (ED-11).
- **R2, editor state object:** an `EditorApp` (or `EditorContext`) owns the state and frame steps that `main()` holds today; `main()` parses arguments, creates the app and runs it. Behavior is unchanged (ED-1).
- **R3, command registry:** every menu command and shortcut runs through a `CommandRegistry` entry (name, JSON argument schema, `enabled`, `execute`) that returns one `CommandResult` (status, message, data). The existing result types and status channels converge on it. Commands are listable with their schemas (ED-9).
- **R4, session entry points:** `--scene <file>` opens a scene at start; File > New Scene (a registry command) clears to an empty scene; `--log-file <path>` mirrors every log line to a file; an in-memory ring buffer keeps the last lines with sequence numbers for later queries (ED-7, ED-10).
- **R5, deterministic frames:** the scene clock (sky time, fog drift, wind) and the Play step come from an injectable clock; a fixed-step mode advances them by exact deltas; the viewport can render at an explicit size independent of the panel (ED-3).
- **R6, colour capture:** the RHI reads back a colour image region synchronously (bounded, outside frame recording, like ADR-0017's texel readback); the editor writes the viewport's final image to PNG through a `capture_view` command (ED-4).
- **R7, GPU timings:** each scene-renderer pass records GPU timestamps and a debug label; the Renderer tab shows per-pass GPU milliseconds, and RenderDoc shows the pass names (RND-6).

## Architecture approval boundary

- **Approved (ADR-0040, 2026-12-12):** R1-R7, including the additive RHI APIs (colour readback, timestamp queries, debug labels) and the PNG writer from the existing stb package.
- **Needs the human:** removing a feature, changing the scene format (M41's v6 is already approved), or any dependency beyond ADR-0040.

## Bounded non-goals

- No automation endpoint, CLI, MCP or scenario replay (M41).
- No UI redesign, keymap or multi-selection (M50).
- No render-graph rewrite (M44).

## Feature exit criteria

- R1-R7 are delivered with behavioral tests and live editor checks with clean validation logs.
- M40 converges with the human demo: open a scene by flag, run commands, capture a PNG, read per-pass GPU times.
