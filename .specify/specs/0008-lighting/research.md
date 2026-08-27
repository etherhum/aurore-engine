# Research: 0008 — Lighting (M8, Phase 8: multi-light storage + culling)

Scope reminder: this research is for Phase 8 only — multi-light storage
and culling. Shadow mapping (any technique) is explicitly Phase 8b/M9
and is not researched here (see `ROADMAP.md`'s 2026-08-27 split).

## Question 1 — Clustered forward vs. tiled forward vs. (tiled/clustered)
deferred shading

Priority-ordered sources consulted: Olsson & Assarsson, "Clustered
Deferred and Forward Shading" (HPG 2012, peer-reviewed — the foundational
paper introducing 3D view-frustum clusters/froxels for light culling,
covering both a deferred and a forward variant); Andersson & Barré-Brisebois
(Ubisoft/id? — actually EA), plus id Software's own public talks on DOOM
(2016)'s Advanced Lighting/rendering (Tiago Sousa & Jean Geffroy, SIGGRAPH
2016 "The Rendering of DOOM" / earlier iDTech "Rendering the World of Far
Cry 4"-style GDC talks by the same authors establish tiled/clustered forward
in a shipped forward renderer, not a deferred one); Google's Filament
official documentation (`Filament.md.html`, "Lighting" chapter — clustered
forward shading with froxel-based culling, fully open-sourced reference
implementation); Unity's HDRP documentation on Cluster-based light culling;
Wicked Engine and bgfx public engineering write-ups (community-tier,
cross-checked only, not relied on alone).

**Finding, converging across all of the above:**
- **Clustered** (3D, frequently depth-sliced-logarithmically) culling
  strictly dominates **tiled** (2D screen-space only) culling for scenes
  with meaningful depth complexity, because tiled culling can only reject
  lights that don't overlap a tile's full depth range (near-to-far), which
  degrades badly with many lights at very different depths in the same
  screen tile (a classic tiled-forward failure case, explicitly called out
  by Olsson & Assarsson as the motivation for adding the Z axis). Clustering
  adds a third (depth) dimension, at the cost of one more indexing
  computation per pixel (view-space Z -> logarithmic slice index) and one
  more dimension to the index-list build compute pass.
- **Forward vs. deferred**: deferred shading's traditional advantage
  (decoupling material evaluation from lighting, letting a G-buffer be
  shaded once regardless of overdraw) is irrelevant to *this specific
  problem* (multi-light culling) — clustering/tiling is a lighting-cost
  optimization independent of forward/deferred; Olsson & Assarsson's paper
  and Filament's docs both explicitly demonstrate clustered light lists
  applied to a **forward** shading pass with no G-buffer at all
  ("clustered forward shading"). Deferred's real benefits (MSAA cost,
  overdraw with heavy fragment shaders, decoupled material complexity) are
  not problems Aurore has today (single fixed BRDF, no MSAA yet, low
  overdraw scenes) and switching to deferred would be a renderer
  architecture change (new G-buffer passes, new render-graph resources,
  transparency handling becomes a forward-pass special case again anyway)
  with no offsetting benefit for this milestone's actual goal. Aurore has
  been a forward renderer since M3 (single color+depth pass); Phase 8's
  job is multi-light storage/culling, not a renderer-architecture change —
  switching to deferred would itself require a separate ADR-gated decision
  per AGENTS.md Section 7 and is not justified by anything in this research.

**Decision: clustered forward shading** (3D depth-sliced clusters/froxels,
logarithmic Z slicing per Olsson & Assarsson/Filament's documented
convention, since linear Z slicing wastes resolution on distant geometry
and starves near-camera clusters — the standard fix documented by both
sources), applied on top of the existing forward color+depth pass — no
G-buffer, no deferred pass, no renderer-architecture change.

**Rejected alternatives:**
- Tiled-only (2D, no depth slicing): simpler (no Z-slice math, no 3D
  cluster grid), but strictly worse light-rejection quality at depth
  discontinuities — explicitly the problem clustering was invented to fix.
  Rejected because Aurore's own eventual scenes (once Phase 9/10 add real
  content) will have exactly this depth-complexity problem, and there is
  no engineering-cost reason to accept the worse technique when clustering
  is not meaningfully harder to implement (same index-list data structure,
  one more dimension).
- Clustered/tiled deferred: no offsetting benefit for Aurore today (no
  MSAA, no heavy per-material fragment cost, no established G-buffer);
  would require a renderer-architecture change (human-approval-gated per
  AGENTS.md Section 7) with no problem it solves that clustered forward
  doesn't already solve for this milestone's scope. Revisit only if a
  future milestone concretely needs deferred's actual benefits (e.g. many
  expensive material lobes, heavy per-pixel overdraw, screen-space
  effects that want a G-buffer).
- Naive per-fragment loop over all lights (no culling at all): trivially
  simple, explicitly what "no culling" would mean, but defeats the
  purpose of Phase 8 (`ROADMAP.md` explicitly asks for "storage +
  culling", not just storage) and does not scale — rejected as not
  meeting the phase's own stated goal, not because it's technically wrong
  at small light counts.

## Question 2 — Cluster/tile data structure and light-index storage

All three primary sources (Olsson & Assarsson 2012; Filament docs; DOOM
2016 talk) converge on the same two-buffer pattern:
1. A fixed 3D grid of clusters (e.g. 16x9x24, DOOM 2016's published grid
   size, screen-space X/Y tiles x logarithmic-depth Z slices), each
   storing a `(light_count, first_index)` pair (or an equivalent
   offset+count) into...
2. ...a flat, shared **light index list** buffer: a single large array of
   `uint32` light indices, populated by a **compute pass** that, for each
   cluster, tests the cluster's world-space (or view-space) AABB/frustum
   against every light's bounding sphere and appends surviving light
   indices — the classic "light list build" compute shader.

This requires: (a) a separate GPU-visible **light data buffer** (array of
per-light structs: position/direction, color, intensity, radius/range,
type), analogous to M6's `MaterialParams` storage buffer but per-light
instead of per-material; (b) a **cluster metadata buffer** (per-cluster
light count + offset); (c) the **light index list** buffer itself; (d) a
**compute shader** that builds (b)/(c) from (a) once per frame (or when
the light set/camera changes) — this is the one genuinely new engine
capability Phase 8 needs that no prior milestone has required (see
Question 4 below).

**Decision:** adopt this same three-buffer structure (light data buffer +
per-cluster count/offset buffer + flat light index list buffer), populated
by a compute pass, consumed by the existing fragment shader — exact struct
layouts and cluster-grid dimensions specified in plan.md.

## Question 3 — How many lights, which types, for M8 without
over-engineering

Precedent check: this project has repeatedly rejected speculative
capacity/generality ahead of concrete need (Phase 4b's streaming
deferral, job-system v0's simple thread pool, `VK_EXT_descriptor_heap`
rejection, M6's `kMaxMaterials = 256` — a fixed, small, honestly-documented
cap rather than a dynamically-growable or needlessly huge one).

Reference points from the sources above: DOOM 2016's published cluster
grid budget targets hundreds of dynamic lights per frame in a shipped
AAA game; Filament's default sample/demo configuration supports on the
order of a few hundred. Aurore currently has **zero** scene/ECS
infrastructure (Phase 9/10 not started) and exactly one sample
(`pbr_demo`) with 6 hardcoded objects — there is no real scene that would
ever populate hundreds of lights today. Mirroring M6's `kMaxMaterials`
precedent (a small, fixed, clearly-documented cap sized for "enough to
prove the mechanism convincingly," not "as many as shipped AAA engines
support"):

**Decision: `kMaxLights = 64`** for M8 — enough to populate a visually
convincing multi-light demo (see Question 5) with headroom to demonstrate
culling actually rejecting lights per-cluster (a demo with only 3-4 lights
would not convincingly prove culling is doing anything), while staying
firmly in "small, fixed, honest" territory consistent with project
precedent. Trivially raised later (a single constant) once real content
(Phase 10+) creates concrete pressure — exactly the pattern already used
for `kMaxTextures`/`kMaxMaterials`.

**Light types: directional (carried over from M7, now folded into the
same light array as light type 0) + point lights (type 1).** Point lights
are the standard next step in every source above and are the type that
actually benefits from clustering (a directional light affects every
cluster equally — it doesn't need culling at all; point/spot lights are
exactly what clustered culling exists to reject cheaply). **Spot lights
are an explicit non-goal for M8** (see spec.md) — they need an additional
cone-angle/falloff parameter and are not required to prove the
clustering/culling mechanism (a point light's bounding sphere is
sufficient to demonstrate correct per-cluster rejection); adding them
later is a small, additive change to the same light-array struct (a new
`type` value + 1-2 extra float fields), not an architectural one — this
project's established "small scoped addition, not speculative" pattern
(mirrors M7 rejecting normal mapping/AO/emissive from `MaterialParams`
for the same reason).

## Question 4 — Compute pipeline: does the RHI have one already?

**No.** Verified directly against the codebase (`engine/rhi/include/
aurore/rhi/pipeline.hpp`, `engine/rhi/vulkan/src/vulkan_pipeline.*`,
`engine/render_graph/`): `ShaderStage::Compute` exists only as an enum
tag consumed by the shader-system's compile/reflection layer
(`engine/shader_system/`, which already compiles `.slang` compute
entry points — confirmed via its test fixtures, e.g.
`valid_compute.slang`, `SV_DispatchThreadID`); nothing downstream (RHI,
render graph, any sample) creates a `VkPipelineBindPoint::COMPUTE`
pipeline, records `vkCmdDispatch`, or has ever needed a compute pass.
`vulkan_device_selection.cpp` does already require/select a queue with
`VK_QUEUE_COMPUTE_BIT` (bundled into the existing universal
graphics+compute+transfer+present queue — no separate async-compute
queue exists or is proposed here), so no new queue-family/device-creation
work is needed, only pipeline-creation and command-recording support.

Phase 8's light-list build (Question 2) is the **first concrete need**
for a compute pipeline anywhere in this engine. This means M8 must add,
to the RHI's public interface: a `ComputePipelineDesc`/`create_compute_
pipeline()` entry point, and a `dispatch()` method on `CommandList`
(mirroring `draw_indexed()`'s existing shape), plus render-graph support
for a compute pass (a new `PassType`/resource-access declaration so the
graph can correctly barrier compute-written buffers before the
fragment shader reads them — reusing the existing Synchronization2
barrier machinery from ADR-0006, not inventing new synchronization
primitives).

**This is flagged, per AGENTS.md Section 7, as a new-public-API /
architecture-adjacent point requiring human approval before
implementation** (adding a first-ever compute capability to the RHI and
render graph) — it is additive (does not change any existing graphics
pipeline/API surface) but is new public surface on a system
(`engine/rhi`) explicitly named in Section 7's approval-gate list. See
plan.md and spec.md's "Open questions" for the exact framing of what is
being asked.

**Rejected alternative — build light lists on the CPU instead of a
compute shader:** technically avoids the RHI gap above, but is rejected
because (a) it is the opposite of every source's documented approach —
CPU-side culling of dozens of lights against a 3D cluster grid re-run
every frame is exactly the kind of per-frame CPU cost real-time engines
moved to the GPU for; (b) it would need to upload the resulting index
list to the GPU every frame anyway (no bandwidth savings over doing the
culling on the GPU directly against GPU-resident light data); (c) it
teaches/builds nothing transferable toward Phase 8b (shadow map cascades
frequently also use compute-adjacent techniques) or later GPU-driven
work (Phase 19). A CPU fallback is not proposed even as an interim step;
the compute pipeline addition is small in isolation (one pipeline type,
one dispatch call, one render-graph pass kind) and is the correct
foundation to build on rather than a detour.

## Question 5 — Populating multiple lights without a scene/ECS

Consistent with M7's `pbr_demo` precedent (hardcoded C++ arrays, no
scene/ECS infrastructure invented ahead of Phase 9/10): **a new sample,
`samples/lighting_demo`, hardcodes an array of `kMaxLights`-or-fewer
point lights directly in C++** (position, color, intensity, radius),
optionally animated (e.g. orbiting/moving over time via a simple
per-frame CPU update writing back into the light data buffer) purely to
make culling *visibly* demonstrable (lights moving between clusters over
time, e.g. via a RenderDoc capture sequence or an on-screen debug
overlay showing per-cluster light counts) — mirroring M1/M3/M7's
established "small, self-contained sample-side data, no premature
infrastructure" pattern. No scene file format, no `Light` component, no
ECS — that is Phase 9/10's job, explicitly out of scope here (see
spec.md non-goals).

## Prior art referenced

- Ola Olsson, Markus Billeter, Ulf Assarsson, "Clustered Deferred and
  Forward Shading", High Performance Graphics 2012 (peer-reviewed) —
  foundational clustered-lighting paper; the primary basis for the
  3D froxel/cluster grid and light-index-list data structure adopted
  here, and for logarithmic Z-slicing.
- Tiago Sousa & Jean Geffroy (id Software), "The Rendering of DOOM"
  (SIGGRAPH 2016 Advances in Real-Time Rendering course) — shipped-game
  evidence for clustered/tiled forward shading in a AAA forward renderer,
  published cluster grid dimensions.
- Google Filament, official documentation (`Filament.md.html`,
  "Lighting" / "Clustered forward rendering" sections) — open-source
  reference implementation confirming the same data structures and
  forward (not deferred) application, actively maintained as of 2026.
- Unity HDRP documentation, "Cluster-based light culling" — corroborating
  industry adoption in a second major shipped engine, community/official
  mixed tier, cross-check only.
- This project's own prior ADRs/decisions cited as precedent for scope
  discipline: Phase 4/4b split, job-system v0, `VK_EXT_descriptor_heap`
  rejection (spec 0003), `kMaxMaterials = 256` (spec 0006).
