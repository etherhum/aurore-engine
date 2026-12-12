# Research: agent tooling objective (M40-M41, features 0041 and 0042)

Status: prepared by 0040:T005 (2026-12-12) through `/objective`; shared by 0041 and 0042.

## Objective

- **Human (program request, recorded as [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) Decision 1.2; paraphrased):** tools that cut Claude's test time and context use, for example an agent-compatible editor whose menus and cameras scripts can reach; the tooling stage is an editor command layer exposed as an MCP server, a scenario-replay mode with reference-image comparison, and a generated code map.
- **Restated:** an agent can drive the real editor (scene, entities, camera, Play, captures, logs) through stable commands, replay a scenario headlessly and compare its frames with reference images, without a human at the screen.

## Starting point (audit, re-verified on main `5f58838`)

- `editor/main.cpp` is 1,712 lines; `main()` holds about 40 editor-state locals captured by about 20 lambdas (ED-1). Nothing outside `main` can reach the state.
- A command seed exists: `MenuCommand` (25 entries, `editor/menu_bar.hpp:21-60`) and the CPU-tested `execute_menu_command`; the `*_authoring.hpp` functions are ImGui-free over `(registry, history)`; component JSON (de)serialization exists (`scene/component_serialization.hpp`).
- 39 editor `.cpp` files are compiled twice, into the editor and into `aurore_tests` (`tests/CMakeLists.txt`), because there is no editor library (ED-11).
- Logging is stdout only (`engine/core/src/logging.cpp`, `spdlog::stdout_color_mt`), with no file, ring buffer or sequence numbers (ED-7).
- The editor flags are `--project` only (`editor/editor_args.cpp`); a hard-coded demo scene is always built (ED-10).
- Frames depend on wall clocks (`main.cpp:423` scene clock for fog and wind; `play_session.hpp:252` Play ticks) and on the ImGui panel size (ED-3).
- The only GPU readback is one `R32G32_UINT` texel (`rhi/device.hpp`, ADR-0017's picking path) (ED-4). There are no GPU timestamps or debug labels per pass (RND-6).
- Entity identity is `index:generation`, which changes on load and undo (ED-5).
- The CI runners are Windows services running as NETWORK SERVICE in session 0 (`scripts/setup_ci_runner.ps1`). Whether Vulkan can render offscreen there is unproven (KI-0001).
- The code map is already generated (0040:T004, `scripts/update_code_map.ps1`); it leaves this objective.

## Model Context Protocol

- MCP is JSON-RPC 2.0. Its stdio transport has the client launch the server as a subprocess; the server reads requests on stdin and writes responses on stdout ([transports, 2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports); [stdio, latest](https://modelcontextprotocol.io/specification/latest/basic/transports/stdio)). Streamable HTTP is the other standard transport ([2025-06-18](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports)).
- Official SDKs exist for TypeScript, Python, Go, Swift and others ([Go SDK](https://github.com/modelcontextprotocol/go-sdk)); none is C++. The spec keeps moving (revisions 2025-03-26, 2025-06-18, 2025-11-25, 2026-07-28), so the protocol surface Aurore depends on should stay small: `initialize`, `tools/list`, `tools/call`, and image content for captures.
- Consequence: the editor should not speak MCP itself. Claude Code launches an MCP server per session, while the editor is a long-lived GUI the human also uses. A small bridge process (stdio MCP to the editor's local automation endpoint) lets the agent attach to a running editor and keeps MCP churn out of the engine.
- Bridge language options: C++ with nlohmann_json (already a dependency; about 300-500 lines for the subset above; same toolchain on macOS) or Python with the official SDK (less code, but a new runtime and package dependency on Windows and the Mac).

## Determinism and capture

- Reproducible frames need a fixed simulation step, an injected scene clock (fog drift, wind, sky time), fixed seeds, a render size independent of the dock layout, and either no temporal effects or N warm-up frames. Aurore has no TAA today; fog and grass animate from the scene clock.
- Capture: a colour-image readback added to `rhi::Device` beside ADR-0017's texel readback (a bounded synchronous copy to a host-visible buffer), then a PNG writer. stb is already a dependency; `stb_image_write` is a header in the same package.
- GPU timing: Vulkan timestamp queries (`vkCmdWriteTimestamp2`, `timestampPeriod`) and `VK_EXT_debug_utils` labels give per-pass GPU milliseconds and names in RenderDoc.

## Reference images

- NVIDIA FLIP is a perceptual difference metric for rendered images, BSD 3-Clause, with a single C++ header and a CLI; its repository also ships tinyexr and stb code under their licenses ([NVlabs/flip](https://github.com/NVlabs/flip), [paper](https://research.nvidia.com/publication/flip)). It is the state of the art for renderer regression, and most useful across backends (M47-M49).
- A simpler in-house metric (PSNR plus a maximum per-pixel difference and a count of differing pixels) needs no dependency and is enough for same-GPU, same-backend regression, where frames should match almost exactly.
- **Chosen (ADR-0040 Decision 3):** FLIP with 1920x1080 references in Git LFS; the notes below are the options weighed.
- Storage: 8-12 reference PNGs at 640x360 are about 0.2-0.5 MB each, so plain Git is affordable for one backend; Git LFS needs the extension on every clone and on the Mac, and counts against LFS quotas.

## Running GPU checks unattended

- The runner services run in session 0 without a desktop. Offscreen Vulkan (no swapchain) may still work there with the AMD driver; this must be measured, not assumed.
- If it fails, the fallbacks are: the agent runs the same scenario script locally during `/next` validation (the PC is on whenever an agent works), or a second runner in the human's interactive session (a trust-boundary change: it runs CI jobs with the human's logon).

## Entity identity for automation

- Agents and scenarios must address the same entity across save, load and undo. `index:generation` does not survive them; names are not unique.
- Options: a persistent 64-bit entity GUID stored in the scene (a schema v6 change with migration from v1-v5, also wanted by prefabs and the CORE-6 asset database), or addressing by hierarchy path with names, deferring the GUID to M42.
