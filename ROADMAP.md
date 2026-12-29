# Aurore Engine — Roadmap

This roadmap is evolutive (Constitution/AGENTS.md rule: "roadmap can change,
changes must be documented, never rewritten silently"). It is
dependency-aware: a phase cannot become "current" until its dependencies are
DONE. Detailed task-level breakdown lives in milestone specs, not here.

`PROJECT_STATUS.md` owns the selected checkpoint. `MILESTONES.md`'s
execution index owns current milestone closure/dependencies and maps phases
to feature bundles. Atomic ordering/evidence lives in feature `tasks.md`.
This document is not an atomic implementation queue; deferred phases do
not become eligible merely because they appear before another heading.

## Dependency spine (simplified)

```
Platform -> Window -> Vulkan Context -> Device -> Resource System
  -> Shader System -> Pipeline System -> Render Graph -> Materials
  -> Lighting -> Advanced Rendering -> Ray Tracing
```

ECS, Physics, Animation, Audio, AI branch off once there is a working
render loop + scene representation; Editor branches off once ECS + Scene
+ basic rendering exist.

## Phases

- **Phase 0 — Project Foundation**
  Repository, documentation system, constitution, ADR process, CMake +
  vcpkg skeleton, CI skeleton, environment diagnostic script, first spec.
  No engine code yet beyond an empty buildable target.

- **Phase 1 — Platform Layer**
  Windowing (win32), input plumbing, application/engine loop skeleton,
  logging, basic memory/allocator scaffolding, job system v0.

- **Phase 2 — Vulkan RHI**
  RHI interface design, Vulkan backend: instance/device/queues, swapchain,
  command submission, sync, validation layers wired in, first triangle.

- **Phase 3 — Rendering Foundation**
  GPU resource manager (buffers/textures), descriptor/bindless model,
  render graph v0, first textured mesh on screen.

- **Phase 4 — Resource Lifetime Correctness**
  Safe bindless descriptor slot reuse under in-flight command buffers
  (resolves TD-0002), generalized create/destroy paths for textures and
  buffers created/destroyed at runtime. Deliberately small and scoped:
  this phase exists because Phase 6 (Materials) requires it, not
  speculatively. Streaming and async transfer queue are explicitly
  OUT of scope here — see Phase 4b.

- **Phase 5 — Shader System**
  Shader compilation pipeline, reflection, permutations, caching, hot
  reload (Slang adopted in ADR-0007; hand-maintained descriptor layouts
  validated by reflection, with Debug-only subprocess hot reload).

- **Phase 6 — Materials**

- **Phase 4b — GPU Resource Streaming (deferred from Phase 4)**
  Staging uploads at scale, async transfer queue, resource
  streaming/eviction. Deliberately placed after Materials/PBR (Phase 7)
  rather than immediately after Phase 3: no real multi-asset scene
  exists before then to design a streaming/eviction policy against, and
  building it earlier would be speculative complexity ahead of an
  actual need (same rationale already applied to job-system v0 and to
  rejecting VK_EXT_descriptor_heap in M3). Revisit exact placement once
  Phase 6/7 content volume makes memory pressure concrete; may also be
  folded into Phase 12 (Asset Pipeline) if that turns out to be a
  better-fitting home once its cook/dependency-graph design exists.

- **Phase 7 — PBR**
- **Phase 8 — Lighting** (multi-light storage + culling, e.g.
  clustered/tiled forward shading)
- **Phase 8b — Shadows** (shadow mapping — deferred from Phase 8;
  split for the same reason Phase 4/4b were split: multi-light
  storage/culling and shadow mapping are each substantial enough to
  warrant their own scoped milestone, not one giant "Lighting" phase.
  M9 (2026-09-10) implemented cascaded shadow maps for the directional
  light only. M23 (2026-12-29) adds shadow maps for up to four spots at a time;
  those of point lights (cube maps) stay deferred to a future milestone,
  not yet numbered/scheduled, per M9's research-backed recommendation
  (human-approved at spec 0009-shadows T001) — see `MILESTONES.md`'s
  M9 entry.)
- **Phase 9 — ECS** (sparse-set, from scratch; ADR-0008)
- **Phase 10 — Scene System** (serialization, scene graph, save/load)
- **Phase 11a — Editor Shell** (dedicated editor executable using Dear
  ImGui, viewport displaying scene rendering (bounded direct-pass exception: ADR-0010), hierarchy
  panel reading the Scene system, load/save UI — split from Phase 11
  for the same reason Phase 4/4b and 8/8b were split: this is a
  substantial, independently-demonstrable body of work on its own)
- **Phase 11b — Editor Inspector & Gizmos** (component property editing,
  transform manipulation gizmos — deferred from Phase 11a; needs the
  editor shell to exist first)
- **Phase 12a — Asset Pipeline Foundation** (asset UUID sidecars, glTF
  mesh import/cache, MeshRenderer serialization; ADR-0011)
- **Phase 12b — Asset Pipeline Deepening** (partially scheduled below:
  project catalog/import, persistent texture/material assets and browser;
  cooking, streaming, dependency-graph deepening and broad hot reload remain
  deferred, unscheduled; not blanket Phase 12b implementation approval).
- **Phase 13a — Physics Foundation** (M15 COMPLETE; Jolt backend ADR-0004,
  integration ADR-0013). Rigid bodies, box/sphere colliders and live
  falling-boxes sample delivered. The 2026-10-12 technical contract remains
  intact; foundation delivery is not a playable controller.
- **Bounded scene-authoring / visual-quality block — before Phase 13b**:
  the ordered M16–M25 stages below are approved product scope, not approval
  of unchosen implementation designs.
- **Phase 13b — Playable Character Controller** (vertical slice #5, distinct
  from delivered 13a). ADR-0024 (2026-12-03) made it the next priority: the
  playable-character block M24, M26-M30 (collision authoring, editor
  Play/Stop, input, the character controller, the camera and the walking
  skeleton) comes before spotlights (M23) and the reference-scene capstone
  (M25), with polish (M31) after it; see "Playable-character priority" below.
- **Nature and atmosphere block (ADR-0032, 2026-12-05)** — after M31: M32 physical
  sky and sun, M33 volumetric fog and light shafts, M34 terrain, M35 vegetation,
  M36 volumetric clouds, M37 particles, then M25 as the nature reference-scene
  capstone; it pulls bounded parts of Phases 16 and 17 forward. Paused after M35
  (2026-12-11, ADR-0032 amendment); the human resumed M36 on 2026-12-26, after
  M50, and M37 on 2026-12-27; both are complete since that day. M25 resumed on 2026-12-29, after M52 and M53. See
  "Nature and atmosphere block" below.
- **Phase 14 — Animation**: M51 [0054-skeletal-animation](.specify/specs/0054-skeletal-animation/spec.md)
  (COMPLETE 2026-12-28, [ADR-0057](docs/decisions/ADR-0057-skeletal-animation.md)) came before M25 and M23
  (ADR-0032 amendment). Later, without a date: inverse kinematics, ragdolls, an animation graph
  editor, root motion, facial animation, morph targets, retargeting, crowds.
- **Phase 15 — Audio**
- **Phase 16 — VFX / Particles**
- **Phase 17 — Advanced Rendering** (GI, volumetrics, temporal upscaling)
- **Phase 18 — Ray Tracing** (shadows, reflections, AO, GI, hybrid)
- **Phase 19 — GPU-Driven Rendering** (indirect draw, mesh shaders,
  virtualized geometry research)
- **Phase 20 — Advanced GI**
- **Phase 21 — Gameplay Framework**
- **Phase 22 — Complete Game** (first shippable vertical game slice)
- **Phase 23+ — Research / Experimental / AAA-tier stretch features**

## Approved scene-authoring sequence (2026-10-13)

Human approval: “Alright seems good to me, document all of this (roadmap,
project status, ETC) so we can start work on it at the next /new and /next.”
This approves product priority/scope only. Public API, ownership/memory,
renderer integration and serialization choices still require their bounded
research/design and explicit human approval gates. Feature folder numbers
are not engine milestone numbers: feature 0018 is M16; 0016/0017 were
maintenance, not engine M16/M17.

The seven primary stages retain this order: viewport selection → project
assets/import → lit editor scenes → textured PBR materials → asset browser
placement → HDR skylight → spotlights. Essentials, collision authoring and
reference-scene acceptance were inserted below before the controller; ADR-0024 (2026-12-03) moved the reference-scene capstone and spotlights after the playable walking skeleton.

| Order / engine milestone / phase | Feature ID and path reservation | Approved bounded scope |
| --- | --- | --- |
| 1 / M16 / 11c | 0018-editor-viewport-selection | Viewport click picking, one shared selection synchronized with hierarchy/inspector/gizmo, input exclusion and stale-entity/scene safety; sane fresh default dock layout. |
| 2 / M17 / 11d | 0019-editor-authoring-essentials | Persistent entity names, duplicate, frame selection and undo/redo for create/delete/transform; separate bounded tasks/design gates, no silently chosen parent-child duplication policy. |
| 3 / M18 / 12b-import | 0020-project-assets-static-import | User-facing import and project-managed external files; persistent UUID→path catalog/relaunch resolution including built-ins; richer static opaque glTF 2.0, preferably self-contained GLB while retaining .gltf/tinygltf/sidecar identity; node transforms, multiple needed primitives, normals and UVs; reject unsupported inputs/extensions clearly. |
| 4 / M19 / 12c-lit | 0021-editor-lit-scene-rendering | Reuse delivered sample PBR, directional/point lights, clustered culling and directional CSM in reusable scene rendering; editor light authoring/persistence. These capabilities now run in the editor through the reusable `engine/scene_renderer` (M19 COMPLETE, delivered through 0021:T007, PR#121); no duplicate sample renderer. |
| 5 / M20 / 12d-materials | 0022-textured-pbr-material-assets | Persistent material/texture references, assignment and inspector; base-color, normal, roughness, metallic and AO maps; normals/UVs/tangents, sRGB color versus linear data maps and mipmaps. PNG/JPEG/u8 ordinary images first; preserve the distinction from float HDR IBL. Small licensed rock/wood/metal/calibration content, CC0 recommended. |
| 6 / M21 / 12b-browser | 0023-asset-browser-placement | Searchable mesh/material/texture catalog, rendered thumbnails and preview pane reusing the renderer; viewport asset drag/drop with explicit placement rule and create-selected entity. A basic list may arrive earlier; hierarchy reparent drag/drop is not asset instancing. |
| 7 / M22 / 12e-skylight | 0024-hdr-skylight | Preserve float HDR environment data; actual diffuse/specular IBL with roughness filtering and BRDF support, intensity/orientation authoring. Visible environment optional; sky-image-only is not lighting. Exposure controls require a design gate; no mandatory autoexposure/full GI. |
| 8 / M23 / 8c (after M51 and before M25, ADR-0032 amendment of 2026-12-28) | [0025-spotlights](.specify/specs/0025-spotlights/spec.md) (COMPLETE 2026-12-29, [ADR-0058](docs/decisions/ADR-0058-spotlights.md)) | Cone lights placed and edited in the editor, with soft edges, visible in the fog, with shadows for up to four at a time. Shadows of point lights stay unscheduled. |
| 9 / M24 / 13a-authoring (first of the playable-character block, ADR-0024) | 0026-collision-authoring | Explicit collision authoring: visible imported meshes are not automatically physical. Preserve approved root-entity/meter/box-sphere/runtime-ID-nonserialization boundaries; the collision-authoring design (one `Collider` component with a shape variant, saved with the scene) was approved by ADR-0025 (2026-12-03); broader colliders (capsule with M28, compound or parented bodies) need their own approval. Editor Play/Stop is M26, a separate milestone (ADR-0024). |
| 10 / M25 / 12f-reference (after M52 and M53, ADR-0032 amendment of 2026-12-29) | [0027-reference-scene-acceptance](.specify/specs/0027-reference-scene-acceptance/spec.md) (approved 2026-12-29, [ADR-0061](docs/decisions/ADR-0061-nature-reference-scene.md)) | The nature reference scene; see "Nature and atmosphere block" below. Import, place, edit, save, restart and reload preserve mesh, material, texture, light and collider references, with the logs inspected. |

The [0018 spec](.specify/specs/0018-editor-viewport-selection/spec.md) (M16) and the
[0019 bundle](.specify/specs/0019-editor-authoring-essentials/spec.md) (M17) are
COMPLETE (verified 2026-10-15); the [0020 bundle](.specify/specs/0020-project-assets-static-import/spec.md) (M18)
is COMPLETE (T000-T005 delivered, verified 2026-10-16); and the
[0021 bundle](.specify/specs/0021-editor-lit-scene-rendering/spec.md) (M19, COMPLETE: T000-T007 delivered, verified 2026-11-03)
recorded its T000 research/human architecture gate (ADR-0020, T000 delivered via PR#112; T001, the additive RHI calls, is delivered via PR#114; T001a, the scene renderer extraction, is delivered via PR#115; T002, the editor's Viewport and Renderer tabs on the scene renderer, is delivered via PR#116; T003, the `ecs::Light` component and its scene persistence, is delivered via PR#117; T004, editor light authoring, is delivered via PR#118; T005, the sun's shadows in the Renderer tab, is delivered via PR#119; T006, the live acceptance, is delivered via PR#120; T007, the convergence and the M20 handoff, is delivered via PR#121), the [0022 bundle](.specify/specs/0022-textured-pbr-material-assets/spec.md) (M20, COMPLETE: T000-T007 delivered via PR#122-PR#130, verified 2026-11-06) and the [0023 bundle](.specify/specs/0023-asset-browser-placement/spec.md) (M21, IN_PROGRESS: T000, the architecture research and the human's approval, ADR-0022, is delivered via PR#131; T001, the catalog API, browsing model and Assets panel, is delivered via PR#132; T002, the transient preview loading, is delivered via PR#133; T003, the preview renderer, thumbnail cache and previews in the Assets window, is validated on PR#134; T004-T006 are pending) continues at its next task;
[ADR-0016](docs/decisions/ADR-0016-scene-authoring-priority.md)
records approval boundaries. M21–M25 names above reserve directories under
`.specify/specs/`; they are not links to existing bundles or approved plans.
M19's final task prepared the real 0022 bundle and its first research/approval
task. M20's final task prepared the real 0023 bundle. 0023:T000 recorded the human's approval of
ADR-0022 (delivered via PR#131); 0023:T001 (the catalog API, browsing model and Assets panel) is delivered via PR#132 and 0023:T002
(the transient preview loading) is delivered via PR#133 and 0023:T003 (the preview renderer, thumbnail cache
and UI) is delivered via PR#134, 0023:T004 (the drag/drop placement and material
drop) is delivered via PR#135, 0023:T005 (the live acceptance and measurements) is
delivered via PR#136 and 0023:T005a (the preview slot reserve, approved after the
convergence review) is delivered via PR#137 and 0023:T006 (the M21 convergence and the
M22 handoff: the 0024 bundle prepared with its own research/approval first task) is delivered
via PR#138 and M21 is COMPLETE; 0024:T000 (the HDR skylight research and the human architecture
gate) recorded the human's approval of ADR-0023 and is delivered via PR#139; 0024:T001 (the
sampled-image RHI path) is delivered via PR#140; 0024:T001a (the compute side of the RHI) is delivered via PR#141;
0024:T002 (the environment asset kind) is delivered via PR#142; 0024:T003 (the GPU environment build) is delivered via PR#143; 0024:T003a (the shader integration and renderer inputs) is delivered via PR#144; 0024:T004 (the environment authoring and persistence) is delivered via PR#145; 0024:T005 (the visible-environment pass and the browser/preview finish) is delivered via PR#146; 0024:T006 (the real-editor acceptance) is delivered via PR#147; 0024:T007 (the M22 convergence and the M23 handoff) is delivered via PR#148 and M22 is COMPLETE; MAINT-0028 (File > Import Environment..., KI-0020) is delivered via PR#149 (F2401 and F2402 are delivered); the handoff prepared the 0025 spotlights bundle (DRAFT, first task a research and approval gate) and, at the human's request, MAINT-0028 (File > Import Environment..., KI-0020) which runs first.

No FBX/OBJ, skinning/animation, automated website import or blanket import
format expansion is approved. Obtain real assets with recorded licenses;
CC0 is a recommendation, not permission to scrape/import websites. Terrain is
scheduled as M34 by ADR-0032; full GI, ray tracing, cooking/streaming and broad
hot reload remain deferred.
Existing Phase 14+ direction is unchanged.

## Playable-character priority (2026-12-03, ADR-0024)

Human approval: "Alright, i think the priority for now should be to have this
playable character and do the rest after" (after the agent proposed the
breakdown below and asked whether spotlights stay first). This approves product
priority and the milestone cut only; every design (collider persistence and
shapes, the Play-mode ownership, the input API, the character and capsule API,
the camera model, interpolation) stays gated in the owning bundle's first task.
It amends ADR-0016's order after M22; M23 (spotlights) and M25 (the
reference-scene capstone) are deferred, not cancelled, and resume after M30.

| Order | Milestone / phase | Feature path | Demonstrable outcome |
| --- | --- | --- | --- |
| 1 | M24 / 13a-authoring | 0026-collision-authoring | Add, edit, see, save and reload box and sphere colliders on scene entities |
| 2 | M26 / 13c-playmode | 0029-editor-play-stop | Press Play: physics runs in the editor; press Stop: the scene is exactly as before |
| 3 | M27 / 13d-input | 0030-input-actions | Named actions (move, look, jump) from keyboard, mouse and gamepad with cursor capture |
| 4 | M28 / 13b-controller | 0031-character-controller | A capsule character walks, jumps, takes slopes and steps, blocked by walls, in Play |
| 5 | M29 / 13e-camera | 0032-character-camera | A third-person follow camera without wall clipping, chosen as the scene camera |
| 6 | M30 / 13f-walking-skeleton | 0033-playable-walking-skeleton | Walk, jump and look around a starter scene in Play, end to end (slice #5) |
| 7 | M31 / 13g-character-polish | 0034-character-polish | A character mesh and facing (smooth motion moved to M30 by ADR-0030; animation stays Phase 14) |

M26 and M27 are independent. M24 (0026) is COMPLETE (2026-12-03); M26 (0029) is COMPLETE (2026-12-04); M27 (0030) is COMPLETE (2026-12-04); M28 (0031) is COMPLETE (2026-12-04); M29 (0032) is COMPLETE (2026-12-04; ADR-0029, PR#189-PR#195; T005 prepared the M30 bundle 0033); M30 (0033) is COMPLETE (2026-12-05; ADR-0030, PR#196-PR#202); M31 (0034) is COMPLETE (2026-12-05; ADR-0031, PR#203-PR#208); in its T005 the human chose M31 as the next stage on 2026-12-05 ("M31 character (Recommended)"), so M31 (0034) precedes the deferred M23 and M25; each
milestone's final task prepares the next bundle. Planning conventions for these
bundles: milestones named by user-visible outcome, requirements as observable
behaviour, about three to six tasks each, the research-and-approval first task
kept only for real architecture decisions, and a thin end-to-end path before
deepening any part.

## Vertical slices (functional checkpoints, cut across phases)

1. Window -> Vulkan -> Triangle (end of Phase 2)
2. Camera -> Mesh -> Texture -> PBR (end of Phase 7)
3. ECS -> Scene -> Serialization (end of Phase 10)
4. Editor: create/edit/save a scene (end of Phase 11)
5. Physics: playable character controller (end of Phase 13)
6. Animation: animated character (end of Phase 14)
7. Ray tracing: RT shadows/reflections in a real scene (end of Phase 18)
8. Advanced rendering: a complete, good-looking scene (end of Phase 20)
9. A complete, playable small game (end of Phase 22)

Every vertical slice must leave the engine in a runnable, demonstrable
state — this is what eventually becomes portfolio material (screenshots,
RenderDoc captures, videos).

## How this roadmap changes

Allowed reasons: research reveals a better technology/architecture, a
previously assumed technology becomes obsolete/unavailable, a new
constraint or opportunity appears, or a planned feature turns out not to be
worth building. Any such change must be recorded (this file's history via
git blame is sufficient for minor reorderings; anything reshaping phases
gets a note in `PROJECT_STATUS.md` and, if it reverses an ADR, a new ADR).

### Recorded scope amendments

- 2026-08-26: Phase 4 lifetime correctness separated from deferred 4b
  streaming; existing approved scope/rationale remains in the phase text
  and spec 0004 history.
- 2026-08-27: Multi-light storage/culling separated from Phase 8b shadows;
  point/spot shadows remained an unscheduled approved deferral. M23 delivered those of
  spots (2026-12-29); those of point lights stay unscheduled.
- 2026-09-11: Editor split into 11a shell and 11b inspector/gizmos; delivered
  by M12/M13. Scene, editor and asset contracts are indexed by ADR-0009-0011.
- 2026-09-16: Asset pipeline split into 12a foundation and unscheduled 12b;
  spec 0014 records approval. Its remaining validation is in the milestone
  index/task ledger, not a different roadmap scope.
- 2026-10-06: Human authorized development-protocol audit maintenance
  (feature 0016 / MAINT-0016, ADR-0012). It changes the operating protocol,
  not engine phase ordering; M15's proposed split remains pending.
- 2026-10-12: Explicit three-scope human approval in 0015:T001 establishes
  Phase 13a foundation / 13b playable character controller as the next physics
  milestone, plus independent Jolt workers and complete API/dependency/
  sync/timing contracts. ADR-0013 records integration; no implementation or
  successor bundle is started by this approval checkpoint.
- 2026-10-13: The quoted approval above amends the 2026-10-12 immediate
  product priority: M16–M25 authoring/visual-quality stages now precede 13b.
  The old “controller next” wording is historical, not today's selected
  checkpoint. ADR-0016 amends priority only, not ADR-0013's physics ABI,
  ownership or worker-scheduling contract. No technical design choice or additional
  scheduling change beyond the approved product order is implied.
- 2026-12-11: The agentic and cross-platform foundation program (phase 0b,
  M38+, [ADR-0038](docs/decisions/ADR-0038-agentic-foundation-program.md))
  runs after M35 and before the deferred M36/M37/M25 and Phase 14.

## Nature and atmosphere block (2026-12-05, ADR-0032)

Human approval at 0034:T005: a realistic outdoor nature scene (a real sky and sun,
volumetric clouds, realistic dirt, plants, particles, volumetric atmosphere) is the
next goal; order "Sky first, clouds 5th (Recommended)", "Merge M25, defer M23
(Recommended)". This approves priority and scope only; each stage's design is
gated in its own first task ([ADR-0032](docs/decisions/ADR-0032-nature-atmosphere-priority.md)).

| Order / engine milestone / phase | Feature | Scope |
| --- | --- | --- |
| 1 / M32 / 17a-sky | 0035-physical-sky (COMPLETE 2026-12-06; design ADR-0033) | A physically based sky and sun from an atmosphere model, a sun disc agreeing with the directional light, aerial perspective, sky lighting, authoring and persistence. |
| 2 / M33 / 17b-fog | 0036-volumetric-fog (COMPLETE 2026-12-07; design ADR-0034) | Volumetric fog and light shafts (with the temporal filtering and HDR target they need; ADR-0033 deferred the HDR target here). |
| 3 / M34 / 17c-terrain | 0037-terrain (COMPLETE 2026-12-09; design ADR-0035, view range ADR-0036) | Terrain with layered dirt, grass and rock materials and its collision. |
| 4 / M35 / 17d-vegetation | 0038-vegetation (COMPLETE 2026-12-11; design ADR-0037) | Vegetation: alpha-tested foliage, instancing, wind and scattering. |
| 5 / M36 / 17e-clouds | [0052-volumetric-clouds](.specify/specs/0052-volumetric-clouds/spec.md) (COMPLETE 2026-12-27; design [ADR-0055](docs/decisions/ADR-0055-volumetric-clouds.md)) | Volumetric clouds lit by the sky and sun, made as in Red Dead Redemption 2, and weather that changes clouds, fog and wind. |
| 6 / M37 / 16a-particles | [0053-particles](.specify/specs/0053-particles/spec.md) (COMPLETE 2026-12-27; design [ADR-0056](docs/decisions/ADR-0056-particles.md)) | GPU particles for the outdoor scene (dust, pollen, leaves), and rain and snow from the weather with wet surfaces. |
| 7 / M52 / 17f-time | [0055-time-of-day](.specify/specs/0055-time-of-day/spec.md) (approved 2026-12-29; design [ADR-0059](docs/decisions/ADR-0059-time-of-day.md)) | A clock that moves the sun, a moon and stars at night, and an exposure that adapts to the image. |
| 8 / M53 / 16b-fire | [0056-glow-and-fire](.specify/specs/0056-glow-and-fire/spec.md) (approved 2026-12-29; design [ADR-0060](docs/decisions/ADR-0060-glow-and-fire.md)) | Glowing materials with a soft halo, and a campfire with embers and a flickering light. |
| 9 / M25 / 12f-reference | [0027-reference-scene-acceptance](.specify/specs/0027-reference-scene-acceptance/spec.md) (approved 2026-12-29; design [ADR-0061](docs/decisions/ADR-0061-nature-reference-scene.md)) | The capstone: a forest valley with a camp, by day, at night and in a storm, at 60 frames per second on the M2 Pro, with colliders of a model's own shape. |

The first milestone of Phase 14, M51, came before M25. M23 (spotlights, COMPLETE 2026-12-29) followed it, also
before M25; later phases keep their order after the block.

## Agentic and cross-platform foundation program (2026-12-11, ADR-0038)

Human approval on 2026-12-11, after M35. Before more engine features, the program does five things:
- audits the code base;
- builds tools that let an agent drive and test the engine cheaply;
- moves to a lighter objective-driven workflow;
- cleans up the architecture for large, scalable simulations;
- ports the engine to macOS with a native Metal backend under one parity-enforced backlog.

Answers: "Audit puis outils (Recommandé)", "Backend Metal natif", "Large, avec garde-fous (Recommandé)"; protocol weight delegated to Claude. This approves priority and scope only; each stage's design is gated in its own first task ([ADR-0038](docs/decisions/ADR-0038-agentic-foundation-program.md)). Phase `0b` is this foundation program.

| Order / engine milestone / phase | Feature | Scope |
| --- | --- | --- |
| 1 / M38 / 0b-audit | 0039-agentic-audit (COMPLETE 2026-12-11) | Read-only audit ([report](docs/audit/2026-12-codebase-audit.md)) and the human-approved re-plan. |
| 2 / M39 / 0b-workflow | 0040-workflow-v2 (COMPLETE 2026-12-12) | Lighter protocol: same-PR delivery records, `deliver.ps1`, evidence lint, generated status and rollups, per-PR plus nightly CI, CTest labels, `/objective` with one decision batch per objective, shorter `/next` and AGENTS.md. |
| 3 / M40-M41 / 0b-tooling | 0041-agent-harness (COMPLETE 2026-12-13), 0042-editor-automation (COMPLETE 2026-12-17, [ADR-0040](docs/decisions/ADR-0040-agent-tooling.md)) | Agent harness (editor library, `EditorApp`, command registry, `--scene`, log file and shared workflow), then entity GUIDs, a local endpoint with the `aurore` tool and its MCP mode, deterministic clock, colour capture, GPU timestamps ([ADR-0041](docs/decisions/ADR-0041-agent-agnostic-workflow.md)), scenario replay and pixel-based reference checks (1080p, Git LFS). The code map shipped with M39 (0040:T004). |
| 4 / M42-M45 / 0b-architecture | 0043-architecture-layering, 0044-backend-neutral-rhi, 0045-graph-frame-pipeline, 0046-jobs-and-scale (planned 2026-12-17 by `/objective`; [ADR-0042](docs/decisions/ADR-0042-layering-and-hygiene.md) to [ADR-0045](docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md)) | M42 layering and hygiene (`ecs` kernel, `world`, `procedural`, `scene_io`, error policy, crash-safe saves); M43 a backend-neutral RHI (hybrid bindless, layouts generated from Slang, shader blobs, upload service); M44 one complete graph-built frame pipeline (aliasing, async compute where faster, feature modules, quality profiles, culling); M45 enkiTS jobs shared with Jolt, 50,000-tree physics, asset residency, a world-partition ADR. |
| 5 / M46 / 0b-crossplatform | [0047-cross-platform](.specify/specs/0047-cross-platform/spec.md) (approved 2026-12-21, ADR-0047 and ADR-0048) | Windows primary, SDL3 and AppKit on Mac, ImGui on the RHI, macOS presets, dependencies, scripts and hosted CI; CPU tests on the Mac; Mac-side work deliverable without the Windows PC, and host-aware task selection (ADR-0039 Decision 10). |
| 6 / M47 / 0b-metal | [0048-metal-backend](.specify/specs/0048-metal-backend/spec.md) (approved 2026-12-23, [ADR-0051](docs/decisions/ADR-0051-metal-backend.md)) | The RHI on Metal 4 with metal-cpp, one GPU conformance suite for both backends, the first triangle on the M2 Pro. |
| 6 / M48 / 0b-metal | [0049-mac-editor](.specify/specs/0049-mac-editor/spec.md) (approved 2026-12-24, [ADR-0052](docs/decisions/ADR-0052-mac-editor-and-image-parity.md); the former M49 joined to it) | The scene renderer and the editor on the Mac, nine golden scenes with exact Mac references and a FLIP limit against Windows, Retina density, measured frame times. The async compute measurement and the table of features by backend are deferred (human, 2026-12-24). |
| 7 / M49 / 0b-editor-ui | [0051-editor-ui](.specify/specs/0051-editor-ui/spec.md) (approved 2026-12-24, [ADR-0054](docs/decisions/ADR-0054-editor-interface.md)) | The editor's own widgets and style with ImGui hidden below, one view and a new arrangement, keys, tools, unsaved work, several entities, described fields. |
| later / 0b-ui-core | reserved, no number yet | Our own interface framework below the widgets, without ImGui (ADR-0054 Decision 1). The human chooses its date. |
| 8 / M50 / 17d-lod | [0050-vegetation-lod](.specify/specs/0050-vegetation-lod/spec.md) (approved 2026-12-24, [ADR-0053](docs/decisions/ADR-0053-plant-levels-of-detail.md)) | Simplified versions of plants for distance and shadows, so that the vegetation scenes hold 120 frames per second on the M2 Pro. It waits for M48 and M49 (human, 2026-12-24). |

Re-ordered on 2026-12-11 by the human at 0039:T001 ("Protocole d'abord (Recommandé)"; ADR-0038 amendment). Numbers after M39 are provisional. Further splits or re-orders need a recorded ADR-0038 amendment the human approves. Afterwards the deferred nature-block stages (M36 clouds, M37 particles, M25) and Phase 14 animation resume in the order the human then chooses.
