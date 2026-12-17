# Spec: 0043 - Layering and hygiene (M42 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)"; ADR-0042 to ADR-0045)

## Purpose and ownership

M42 is the first of four architecture milestones. It makes dependencies point down only, so that the scene and simulation never reach the renderer, and cleans up the core services every later stage uses. M43 ([0044](../0044-backend-neutral-rhi/spec.md)) makes the RHI backend-neutral, M44 ([0045](../0045-graph-frame-pipeline/spec.md)) builds the frame on one graph with quality profiles, and M45 ([0046](../0046-jobs-and-scale/spec.md)) adds the job system, physics at scale and asset residency.

[ROADMAP](../../../ROADMAP.md) owns the program order; [MILESTONES](../../../MILESTONES.md) owns stage order; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F4301. This spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state. [ADR-0042](../../../docs/decisions/ADR-0042-layering-and-hygiene.md) owns the design.

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-17):** "Start that objective", accepting the proposal "architecture and cleanup (M42-M45): act on the audit's architecture findings and prepare the rendering layer for a second backend".
- **Restated:** the audit's architecture findings are resolved or dispositioned, so that a native Metal backend (M47-M49) implements generic RHI primitives only, one graph-built frame serves every view, quality scales by profile, work runs on one job pool, a forest of 50,000 trees enters Play, and assets load and unload under budget, with the Vulkan editor rendering byte-identically throughout.
- **Research:** [0043](research.md) (layering), [0044](../0044-backend-neutral-rhi/research.md) (RHI), [0045](../0045-graph-frame-pipeline/research.md) (frame pipeline), [0046](../0046-jobs-and-scale/research.md) (jobs and scale); one planner slice each, re-verified at 9faa7d1.
- **Out of scope:** the platform interface, ImGui on the RHI, macOS presets and runner (M46, RHI-6, CORE-7); the Metal backend (M47-M49); the editor UI (M50); world-partition implementation; reflection and system scheduler (CORE-13); render scale, TAA and upscalers (RND-9); GPU-driven mesh culling.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | Layering and cleanup (ADR-0042) | (a) `ecs` kernel on core + `world` module, `core::AssetId`, `expected` error policy, content-addressed sidecars, retire 4 samples; (b) minimal split, per-file atomic writes; (c) full audit split (`world`, `procedural`, `scene` renamed `scene_io`), otherwise as (a) | (a) | "Full audit split", 2026-12-17 |
| D1a | Confirm the redrafted split: target, directory, namespace and includes renamed to `scene_io` in their own PR (T004b) | (a) as redrafted; (b) keep namespace `aurore::scene`; (c) keep the `scene` name | (a) | "Yes, as redrafted (Recommended)", 2026-12-17 |
| D2 | RHI binding model and shader pipeline (ADR-0043) | (a) hybrid bindless + typed ParameterBlocks, Slang-generated C++ layouts, ShaderBlob manifest, upload service; (b) bind groups only; (c) slot table in `Device` | (a) | "Hybrid bindless (Recommended)", 2026-12-17 |
| D3 | Frame pipeline (ADR-0044) | (a) RDG-style graph, graph first, feature modules, QualityProfile per machine, CPU culling, time-sliced sky; (b) minimal graph extension; (c) as (a) plus transient memory aliasing and async compute now | (a) | "Full RDG now", 2026-12-17 |
| D3a | Acceptance rule for async compute in the redrafted ADR-0044 | (a) a pass is async only where measured faster; (b) async on by default; (c) mechanism built but off | (a) | "Only where it's faster (Recommended)", 2026-12-17 |
| D4 | Jobs, physics, assets (ADR-0045) | (a) enkiTS behind `core::jobs` with Jolt on it, tile compounds, async residency; (b) in-house scheduler; (c) enkiTS but Jolt keeps its pool, synchronous assets | (a) | "enkiTS + residency (Recommended)", 2026-12-17 |

### Bundle

- **ADRs:** ADR-0042, ADR-0043, ADR-0044, ADR-0045 (ACCEPTED 2026-12-17). ADR-0042 and ADR-0044 were redrafted after D1 and D3 and confirmed by D1a and D3a.
- **Milestones:** M42 (0043, F4301), M43 (0044, F4401), M44 (0045, F4501), M45 (0046, F4601), in that order.
- **First task for `/next`:** 0043:T001.
- **Still needs the human:** the human demo at the end of each milestone; the world-partition ADR (0046:T007); any golden-image change (references are never updated without the human).

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, any change to a golden reference, or two failed diagnosis-and-fix cycles.

## Requirements

- **R1, layering:** `aurore_ecs` links only `aurore_core`; components, hierarchy, terrain and vegetation data live in `aurore_world`; generation (noise, scattering) lives in `aurore_procedural`; `aurore_scene` is renamed `aurore_scene_io` and holds I/O only; `AssetId` is `core::AssetId`; a CTest fails if `ecs`, `world`, `procedural`, `scene_io` or `simulation` link `rhi`, `assets` or `materials`, or if `world` links `procedural` or `scene_io` (CORE-1, CORE-12).
- **R2, ECS kernel:** dense per-process type ids, pools in a vector, `const` access that never inserts, allocation-free views; a benchmark records before and after (CORE-5).
- **R3, error policy and saves:** `core::Error` and `std::expected` at the scene, sidecar, metadata and project boundaries; `core::fs::write_atomic`; content-addressed sidecars with an atomic scene replace, so a failure after any file write leaves the previous scene loadable; `Scene::save`/`Scene::load` split into helpers and the O(N²) parent lookup removed (CORE-9, CORE-10).
- **R4, core services:** logging without spdlog in public headers, a runtime level and `--log-level`, compile-time stripping; UTF-8 path helpers everywhere text meets a path, `/utf-8`, and a check against new `path.string()` in `engine/`; shared `is_finite` and wide-string helpers; KI-0023 closed by a live run (CORE-8, CORE-11, CORE-14).
- **R5, legacy cleanup:** four legacy samples, the `INSTANCED_TRANSFORM=0` permutation and the second fixed-step accumulator removed; the renderer's output unchanged (RND-10, CORE-8).
- **R6, test fakes:** shared fake device and command-list bases; RHI headers carry contracts only (RHI-16).
- **R7, disposition:** ED-6 closed (already fixed), CORE-15 closed (no format change; byte layouts documented), RHI-9, RHI-12 and RHI-17 moved to M43.

## Architecture approval boundary

- **Approved when D1 is answered:** ADR-0042, including the new `aurore_world`, `aurore_procedural` and `aurore_physics_types` targets, the `scene` to `scene_io` rename, `core` exposing `nlohmann_json`, the `Scene::save/load` signature change and the sidecar naming on disk.
- **Needs the human:** a scene schema version change, a new dependency, removing any sample beyond the four named, or any golden reference update.

## Bounded non-goals

- No RHI, renderer or shader binding change (M43-M44), except removing the legacy permutation.
- No job system or asset split (M45).

## Feature exit criteria

- R1-R7 are delivered with tests, the golden suite passes unchanged, and the [M42 demo](plan.md#human-demo) runs.
