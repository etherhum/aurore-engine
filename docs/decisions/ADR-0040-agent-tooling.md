# ADR-0040: Agent tooling, an automatable editor with an MCP bridge, scenario replay and reference images

- **Status:** ACCEPTED (2026-12-12, the human's decision batch at 0040:T005 `/objective`, recorded below)
- **Milestones:** M40 (feature 0041, agent harness), M41 (feature 0042, editor automation)
- **Builds on:** [ADR-0038](ADR-0038-agentic-foundation-program.md) Decision 1.2 and its amendment; [ADR-0039](ADR-0039-workflow-v2.md) Decision 6 (one decision batch per objective)
- **Research:** [0041 research](../../.specify/specs/0041-agent-harness/research.md); [audit](../audit/2026-12-codebase-audit.md) sections 4.4 and 6

## Context

Every GPU or UI check needs a human at the screen or a live editor run whose stdout an agent then reads (KI-0001). The editor cannot be driven from outside: its state lives in `main()` locals, edits exist only as ImGui side effects, frames depend on wall clocks and the dock layout, and there is no colour capture. The program (ADR-0038) wants an agent-compatible editor so that agents test and inspect without the human.

## Problem

Which architecture lets an agent drive the real editor, replay scenarios deterministically and compare frames with references, while keeping MCP and its spec churn out of the engine and staying portable to macOS (M46)?

## Options

1. **Automation transport:**
   - (a) the editor serves a local JSON-RPC endpoint (Windows named pipe, later a Unix socket); a separate stdio MCP bridge connects to it;
   - (b) the editor itself speaks MCP over stdio (the agent launches the editor);
   - (c) the editor serves MCP over Streamable HTTP on 127.0.0.1.
2. **Bridge implementation** (with 1a): (a) C++ on nlohmann_json, no new dependency; (b) Python on the official MCP SDK, a new runtime dependency.
3. **Reference-image metric and storage:** (a) in-house PSNR plus maximum difference, references in plain Git; (b) NVIDIA FLIP (BSD-3, single header), references in Git LFS; (c) in-house now, FLIP when backends must be compared (M47).
4. **Entity identity for automation:** (a) a persistent 64-bit entity GUID saved in the scene (schema v6, v1-v5 migrated); (b) hierarchy-path addressing now, the GUID in M42.
5. **Scenario replay host:** (a) the real editor executable with `--scenario` (hidden window, offscreen target); (b) a separate headless executable.

## Decision

1. **Transport 1a.** The editor serves a local-only endpoint: a Windows named pipe whose ACL admits only the current user (a Unix socket on macOS in M46); it never listens on a network interface. A server thread only parses and queues requests; the main loop drains the queue at one fixed point per frame (after the panels, before `ImGui::Render`), captures reply after `finish_frame`, and every reply carries the frame number.
2. **One C++ tool, `aurore`** (the human's suggestion of an `aurore-cli`, chosen with option 2a; no new dependency, nlohmann_json only):
   - subcommands for scripts and agents, printing compact JSON: `aurore scene new|load|save`, `aurore entity query|get|set|create|delete`, `aurore camera set|frame`, `aurore play start|pause|step|stop`, `aurore capture`, `aurore logs`, `aurore wait-frames`, `aurore run <command>`;
   - `aurore scenario run <file>` launches the editor in scenario mode (5a) and collects its frames and log;
   - `aurore golden compare|update` runs the reference-image suite;
   - `aurore mcp` is the stdio MCP bridge (`initialize`, `tools/list`, `tools/call`, image content for captures), registered for Claude Code in a project `.mcp.json`. Its tools mirror the subcommands, so scripts, other agent tools and Claude Code share one path.
3. **Reference images (amended 2026-12-16):** Compare decoded pixels with per-scene limits, report changed counts and error magnitudes, and save an error map on failure. The human approved deferring FLIP in the T007 discussion ("ok go" after reviewing the numerical alternative). T006 reproduced two captures byte for byte across four runs on one GPU. Direct differences expose even small changes and require no additional library. References are 1920x1080 PNGs stored with Git LFS (`.gitattributes`; CI checks out LFS objects).
4. **Identity 4a.** A persistent 64-bit entity GUID component, generated on creation, saved and loaded (scene schema v6, v1-v5 migrated on load), kept through undo and redo, new on duplicate, and used by automation, scenarios and selection.
5. **Replay 5a.** `--scenario <file> --out <dir>` runs the real editor with a hidden window, a fixed render size, the injected clock and fixed step, scripted commands and Play input, and writes PNG frames and a log.
6. **Harness** (approved with the batch):
   - `aurore_editor_core`: the editor's ImGui-free logic as a static library linked by the editor and the tests (ED-11);
   - `EditorApp` owns the editor state that `main()` holds today (ED-1);
   - `CommandRegistry`: a name, a JSON argument schema, an `enabled` check and an `execute` returning one `CommandResult`; the menu, shortcuts, panels and the endpoint dispatch through it (ED-9);
   - `--scene <file>`, File > New Scene, `--log-file <path>` and an in-memory log ring buffer with sequence numbers (ED-7, ED-10);
   - an injectable scene clock, a fixed simulation step in scenario mode and an explicit render size independent of the panel (ED-3);
   - RHI additions: a bounded synchronous colour readback beside ADR-0017's texel readback, GPU timestamp queries and debug labels per scene-renderer pass (ED-4, RND-6); PNG output through `stb_image_write` (already in the stb package).
7. **Local GPU checks (amended 2026-12-17):** The human approved the T008 proposal ("ok" in the discussion of local checks versus a runner). During `/next` the agent runs affected visual checks locally before opening a PR and records evidence. Run the entire suite for milestone convergence and broad rendering changes. Keep CPU and reference file checks in CI. Defer the service probe and GPU job. No runner or trust changes.

## Consequences

- Agents get stable commands, entity GUIDs, captures and logs; agents can replay scenes during development. Local selection saves GPU time but can miss indirect effects. The full milestone run limits that risk.
- The editor gains a local IPC surface: it accepts commands only from the current user's processes, and it never listens on a network interface.
- Git LFS becomes a clone requirement for the reference images (Git for Windows ships it; `brew install git-lfs` on the Mac).
- The scene format moves to v6 (with migration), which ADR-0009's versioning rules cover.
- The RHI gains additive APIs; the Metal backend (M47) must implement them.

## Rejected alternatives

- MCP inside the editor (1b, 1c): couples the engine to a fast-moving spec; 1b cannot attach to the editor the human already runs; 1c opens an HTTP server in the editor.
- A Python bridge on the official SDK (2b): a new runtime and package dependency on both machines for a small protocol subset.
- Immediate FLIP integration adds threshold calibration before a cross-backend need is established. Lower resolutions sacrifice detail. A plain-Git store would grow by about 30 MB per re-baseline.
- A vector-search RAG over the code: exact search, clangd and the generated code map are cheaper and more precise (audit section 6).
- Screen scraping or desktop automation of the editor window: fragile, slow and unreadable for agents.

## Future reconsideration criteria

- An official C++ MCP SDK, or a breaking MCP revision the bridge cannot follow cheaply.
- FLIP was reassessed for M48 on 2026-12-24: [ADR-0052](ADR-0052-mac-editor-and-image-parity.md) adopts it between backends and gives the Mac its own exact set. Reassess the exact comparison if harmless driver or GPU variations repeatedly fail numerical comparisons.
- Reconsider a GPU runner if contributors or platforms multiply, or local coverage misses regressions. An interactive runner still needs separate trust approval.

## Decision batch

Asked on 2026-12-12 at 0040:T005 (AskUserQuestion), answers verbatim:
1. *How does the agent drive the editor; in what is the bridge written?* "a toi de voir le plus adapté. egalement je me demandais si cetait pas mieux de faire ou rajouter un cli (aurore-cli) pour autoomatiser des actions / tests comme creer une scene, prendre des screenshots pour comparaison etc?" Delegated; the CLI suggestion became Decision 2 (one C++ `aurore` tool whose `mcp` mode is the bridge).
2. *How are rendered images compared with references?* "a toi de voir, si ya un autre moyen ou si ya un moyen ultra adapte a mes envies, si besoin repose des questions. 640x460 me parrait petit pour comparer". Delegated; FLIP chosen, and the size and storage asked again:
   - *Reference size and storage?* "1080p, Git LFS (Recommandé)".
3. *Stable entity identity?* "GUID persistant, scène v6 (Recommandé)".
4. *Approve the rest of ADR-0040 as recommended?* "Approuver le reste (Recommandé)".
