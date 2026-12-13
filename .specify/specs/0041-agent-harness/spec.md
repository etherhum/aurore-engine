# Spec: 0041 - Agent harness: a testable editor and shared workflow (M40 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: the human's decision batch for the agent-tooling objective, ADR-0040; prepared by 0040:T005 `/objective`)

## Purpose and ownership

M40 shares editor logic with tests, puts session state in one object and routes menu commands and shortcuts through a registry. M41 ([0042](../0042-editor-automation/spec.md)) adds the automation endpoint, the `aurore` tool, deterministic frames, colour captures, GPU timings, scenario replay and reference images.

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
- **R5-R7 (moved):** deterministic frames, colour capture and GPU timings moved to [0042](../0042-editor-automation/spec.md) as R9-R11 on 2026-12-13 ([ADR-0041](../../../docs/decisions/ADR-0041-agent-agnostic-workflow.md) Decision 3).
- **R8, agent-agnostic workflow:** the protocols, agent roles and procedures live once under `.agents/`, with adapters of a few lines for each agent tool; `scripts/dev.ps1` builds, tests and runs the editor from a plain PowerShell ([ADR-0041](../../../docs/decisions/ADR-0041-agent-agnostic-workflow.md) Decisions 1 and 2).

## Architecture approval boundary

- **Approved (ADR-0040, 2026-12-12; ADR-0041, 2026-12-13 for R8 and the move of R5-R7):** R1-R7, including the additive RHI APIs (colour readback, timestamp queries, debug labels) and the PNG writer from the existing stb package.
- **Needs the human:** removing a feature, changing the scene format (M41's v6 is already approved), or any dependency beyond ADR-0040.

## Bounded non-goals

- No automation endpoint, CLI, MCP or scenario replay (M41).
- No UI redesign, keymap or multi-selection (M50).
- No render-graph rewrite (M44).

## Feature exit criteria

- R1-R4 and R8 are delivered with behavioral tests and live editor checks with clean validation logs (R5-R7 moved to 0042).
- The [M40 demo](plan.md#human-demo) opens a scene by flag, runs New Scene, creates and saves an entity and checks the session log. ADR-0041 Decision 3 assigns PNG capture and per-pass GPU timings to M41.
