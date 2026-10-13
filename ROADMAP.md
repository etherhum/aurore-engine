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
  light only — point/spot-light shadow casting (classic shadow maps /
  cube maps) is confirmed deferred to a future fast-follow milestone,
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
- **Phase 12b — Asset Pipeline Deepening** (dependency graph, cook,
  texture asset identity, hot reload; deferred, unscheduled)
- **Phase 13a — Physics Foundation** (M15, Jolt backend ADR-0004;
  integration ADR-0013). Rigid bodies, box/sphere colliders and a live
  falling-boxes sample; split and complete integration contract approved
  on 2026-10-12 in 0015:T001. Approval is not implementation.
- **Phase 13b — Playable Character Controller** (approved as the next
  physics milestone by 0015:T001; not implemented or assigned a feature
  bundle here). This remains vertical slice #5; falling boxes do not satisfy it.
- **Phase 14 — Animation**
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
  point/spot shadows remain an unscheduled approved deferral.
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
