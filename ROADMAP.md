# Aurore Engine — Roadmap

This roadmap is evolutive (Constitution/AGENTS.md rule: "roadmap can change,
changes must be documented, never rewritten silently"). It is
dependency-aware: a phase cannot become "current" until its dependencies are
DONE. Detailed task-level breakdown lives in milestone specs, not here.

Owning document for "what phase are we in right now": `PROJECT_STATUS.md`.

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

- **Phase 0 — Project Foundation** (current)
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
  reload (research shading language choice for 2026 before committing —
  see future ADR-0006).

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
- **Phase 9 — ECS** (architecture choice researched & ADR'd before coding)
- **Phase 10 — Scene System** (serialization, scene graph, save/load)
- **Phase 11a — Editor Shell** (dedicated editor executable using Dear
  ImGui, viewport rendering the existing render graph output, hierarchy
  panel reading the Scene system, load/save UI — split from Phase 11
  for the same reason Phase 4/4b and 8/8b were split: this is a
  substantial, independently-demonstrable body of work on its own)
- **Phase 11b — Editor Inspector & Gizmos** (component property editing,
  transform manipulation gizmos — deferred from Phase 11a; needs the
  editor shell to exist first)
- **Phase 12 — Asset Pipeline** (importers, UUIDs, dependency graph, cook)
- **Phase 13 — Physics** (Jolt integration, see ADR-0004)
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
