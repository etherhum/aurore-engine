# Spec: 0009 — Shadows (M9, Phase 8b: shadow mapping)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

**Acceptance amendment — 2026-10-12:** The human authorized completion
of pre-M15 milestones on their manual verification: "For the milestones
before M15, which requires a validation with a capture or something, we
can just pass them to completed si I manually checked." For M9, this
accepts human manual attestation and explicitly waives missing historical
RenderDoc shadow-pass/per-cascade depth inspection and capture evidence
per cascade boundary. No such capture was performed; the historical
shadows-on/off screenshots show visible output, not GPU pass ordering,
barriers or individual cascade depth contents. Runtime, test and
Vulkan-validation requirements remain unchanged. This is acceptance on
this date, not backdated evidence; see tasks.md T016/T017. The COMPLETE
header records historical delivery, not the current index closure owned
by `MILESTONES.md`. No future milestone capture policy is changed.

## Summary

Add real-time shadow mapping for the engine's directional light using
**cascaded shadow maps (CSM)**: 4 cascades (practical split scheme),
rendered into a depth-only texture array via a new shadow pass that
executes before the main color pass, sampled with **3x3 PCF** and a
slope-scaled depth bias + normal offset to control acne/peter-panning
(exact technique justification in `research.md`). This requires the
engine's **first depth-only offscreen render target capability** in the
RHI and render graph — new public API surface, human-approval-gated
(see "Architecture decision requiring human approval" below).

**Point-light (and spot-light) shadow casting is an explicit non-goal for
M9**, recommended (research-backed, see `research.md` Question 3) to be
deferred to a fast-follow milestone rather than bundled in — mirroring
this project's Phase 4/4b and Phase 8/8b splitting precedent. M9 proves
the shadow-mapping mechanism end-to-end (offscreen depth rendering,
cascade selection, filtering, bias) for one light type before paying the
additional cost (cube-map-array or 2D-atlas RHI support, 6x render passes
per point light, cubemap-specific depth linearization) for a light type
that is not yet even required by any real scene (Phase 9/10 not started).

## Motivation

`ROADMAP.md`'s Phase 8b entry (2026-08-27 split) reads: "Cascaded shadow
maps for the directional light, classic shadow maps for point/spot
lights — exact technique(s) researched/decided in Phase 8b's own spec,
not pre-committed here." M8 (Lighting) closed with a real multi-light
system (directional + point, clustered culling) but explicitly no shadow
mapping (M8 spec.md non-goals, `MILESTONES.md` M8 entry). Without
shadows, every M7/M8 sample's lighting is visually "correct but flat" —
no light occlusion, no contact grounding, none of the depth cues real
lighting provides. This spec closes that gap for the one light type
(directional) every sample already relies on as its primary light.

The engine still has no scene system or ECS (Phase 9/10 not started);
M9 continues M7/M8's precedent of hardcoding demo content directly in
sample C++ code rather than inventing scene infrastructure ahead of need.

## Requirements

- R1: The view frustum is split into 4 cascades along view-space depth
  using a **practical split scheme** (a lambda-weighted blend of uniform
  and logarithmic splits — see research.md Question 1), each cascade
  covering a near-to-far depth range of the camera frustum.
- R2: For each cascade, a tight-fitting orthographic light-space
  view-projection matrix is computed from that cascade's frustum-corner
  bounding sphere/AABB (in light space), stabilized against camera
  rotation/movement causing visible shadow "swimming" (texel-snapping —
  see research.md Question 1).
- R3: A new depth-only render pass ("shadow pass") renders scene geometry
  into a `kCascadeCount = 4`-layer depth texture array
  (`kShadowMapResolution = 2048` per layer), one layer per cascade, using
  each cascade's light-space view-projection matrix — **before** the
  existing color+depth pass, scheduled by the render graph (new
  capability — see "Architecture decision requiring human approval"
  below).
- R4: The existing Cook-Torrance BRDF fragment shader (M7/M8) is extended
  to: select the correct cascade for its fragment (by comparing view-space
  depth against each cascade's far-split distance), transform the
  fragment's world position into that cascade's light-space clip
  coordinates, and sample the shadow map with **3x3 PCF** (9 taps,
  hardware-comparison sampler) to produce a soft shadow factor
  multiplying the directional light's contribution only (point lights
  remain unshadowed in M9 — non-goal, see below).
- R5: Shadow acne is controlled with a **slope-scaled depth bias**
  (`bias = max(bias_max * (1 - dot(N, L)), bias_min)`) plus a **normal
  offset** (nudging the sampled world position along the surface normal
  before the light-space transform) — the standard combined technique
  (see research.md Question 2) rather than either alone.
- R6: `samples/lighting_demo` (M8) is extended with a hardcoded ground
  plane (a receiver surface — the existing sphere grid has no surface to
  cast/receive visible shadows onto/from in a way a viewer can easily
  judge) and a runtime toggle to enable/disable shadow sampling (for
  before/after comparison), demonstrating cascade-covered shadows across
  the visible depth range. The original real-hardware screenshot/RenderDoc
  capture requirement per cascade boundary is explicitly waived by the
  2026-10-12 acceptance amendment above, not reported as performed.
- R7: Validation layers remain enabled unconditionally in Debug builds;
  zero unexplained Vulkan validation warnings introduced by this
  milestone's changes, including the new depth-only shadow pass and
  texture-array sampling.
- R8: Unit tests cover GPU-independent scope: cascade split-distance
  calculation (pure function, practical split scheme) and light-space
  view-projection matrix construction from a cascade's frustum corners
  (pure function, deterministic given camera/light parameters) — both
  simple, deterministic math worth testing directly on the CPU, unlike
  the BRDF/PCF sampling itself (no CPU reference implementation exists to
  test against — mirrors M7 R9/M8 R9's precedent, consistent with
  `docs/known-issues.md` KI-0001).
- R9: `ShadowCascadeData` (per-cascade view-projection matrix + far-split
  distance) is a fixed-size (`kCascadeCount = 4`) GPU-resident storage
  buffer, following `LightData`/`MaterialParams`' fixed-capacity-buffer
  precedent (no dynamic cascade count).

## Architecture decision requiring human approval (flag before
implementation)

This milestone requires adding the engine's **first depth-only offscreen
render target capability** to the RHI and render graph — new public API
surface on `engine/rhi`, one of the systems AGENTS.md Section 7
explicitly names as requiring human approval before changing. Confirmed
directly against the codebase (not assumed) that this does not exist
today:
- `VulkanCommandList::begin_rendering()` (`engine/rhi/vulkan/src/
  vulkan_command_list.cpp`) unconditionally binds the swapchain image as
  a single color attachment (`rendering_info.colorAttachmentCount = 1`,
  hardcoded) with a viewport/scissor derived from the swapchain's own
  extent — there is no way today to render depth-only (no color
  attachment) into an offscreen image at an independent resolution.
- `ImageDesc` (`engine/rhi/include/aurore/rhi/types.hpp`) has no
  array-layer field — every image is implicitly a single 2D layer; a
  4-layer cascade texture array cannot be expressed today.
- `GraphicsPipelineDesc` (`engine/rhi/include/aurore/rhi/pipeline.hpp`)
  requires a `color_attachment_format`; `vulkan_device.cpp` even
  auto-defaults it to the swapchain's format when left `Undefined` — a
  depth-only pipeline (no fragment color output at all) is not
  representable today without a code change.

Concretely, this spec requires (full detail in plan.md):
1. `ImageDesc` gains an `array_layers` field (default 1, backward
   compatible) and the Vulkan backend creates a `VK_IMAGE_VIEW_TYPE_2D_ARRAY`
   image + per-layer views for the shadow map.
2. `GraphicsPipelineDesc`/`begin_rendering()` gain a depth-only rendering
   mode: no color attachment, an explicit target image view + layer +
   render-area extent (independent of the swapchain's), depth-only
   pipeline creation (`VkPipelineRenderingCreateInfo` with
   `colorAttachmentCount = 0`).
3. The render graph gains the ability to schedule a pass that writes a
   *specific layer* of a depth image-array resource and a later pass that
   samples the *whole array* (the main color pass reading all 4
   cascades) — an extension of the existing `Usage`/`ResourceAccess`
   model (`DepthAttachment` write per layer, `Sampled` read of the full
   array), reusing ADR-0006's Synchronization2 barrier derivation, not a
   new synchronization model.

This is purely additive (no existing graphics-pipeline API used by prior
samples changes) but is genuinely new RHI/render-graph surface, larger in
scope than M8's compute-pipeline addition (that reused set-0's existing
descriptor layout and needed no new image/pipeline capability at all).
**Implementation must not begin until this is explicitly confirmed by the
human** (tracked as tasks.md T001, a go/no-go checkpoint, not a design
task) — mirroring M8's T001 precedent exactly.

## Non-goals (explicitly out of scope for this spec)

- **Point-light and spot-light shadow casting (cube maps, 2D shadow
  atlases, or any other technique)** — research-backed recommendation
  (research.md Question 3) to defer to a fast-follow milestone rather
  than include in M9. Point lights remain unshadowed after this spec;
  `ROADMAP.md`'s Phase 8b framing ("classic shadow maps for point/spot
  lights") is intentionally left for that fast-follow, not silently
  dropped — this is a scoping recommendation for the architect/human to
  confirm, not a unilateral roadmap change (see "Open questions" below).
- **Percentage-Closer Soft Shadows (PCSS), contact-hardening, or any
  variable-penumbra technique** — 3x3 PCF is a fixed, uniform-softness
  filter; PCSS requires an additional blocker-search pass and light-size
  parameter, disproportionate to this milestone's goal of proving the
  cascade/bias/filtering mechanism works at all.
- **Variance shadow maps (VSM), exponential shadow maps (ESM), or moment
  shadow maps** — alternative filterable-shadow-map techniques that trade
  PCF's per-sample cost for potential light-leaking artifacts and extra
  buffer channels/blur passes; PCF is simpler, well-understood, and
  sufficient to demonstrate correct shadow mapping (research.md Question
  2).
- **Cascade blending / smooth inter-cascade transitions** — M9 uses a
  hard cascade-boundary selection (nearest cascade whose far-split
  exceeds the fragment's view-space depth); visible seams at cascade
  boundaries are an accepted, documented limitation (a real, common
  first-pass limitation in every CSM implementation researched),
  revisit only if visually objectionable in a future real scene.
- **Ray-traced shadows** — Phase 18 (Ray Tracing), an entirely different
  technique family, far out of scope.
- **Configurable/dynamic cascade count or per-quality-tier shadow map
  resolution** — M9 uses fixed compile-time constants (`kCascadeCount`,
  `kShadowMapResolution`), mirroring M8's `kClusterGridX/Y/Z` precedent;
  runtime-configurable values are a future-reconsideration item.
- **Scene system / ECS / any general "list of shadow-casting objects"**
  — Phase 9/10. M9's shadow-casting geometry is the same hardcoded sample
  C++ content as M7/M8, mirroring their precedent.
- **Shadow map caching/reuse across frames for static geometry** — every
  cascade is re-rendered every frame in M9 (no static/dynamic split
  exists in the engine's scene representation yet — there is no scene).
  A real optimization opportunity once Phase 9/10 exist, not required to
  prove the mechanism.
- **Any changes to Phase 4b (GPU resource streaming), Phase 9-13 systems,
  or the asset pipeline** — unaffected by this spec.

## Open questions (require human decision before/while implementing)

- **The depth-only offscreen render target RHI/render-graph addition
  (see "Architecture decision requiring human approval" above) is the
  primary point that must be explicitly confirmed before implementation
  starts.** This is new API surface, larger in scope than M8's compute
  pipeline addition, on a Section-7-gated system.
- **Point-light shadow deferral recommendation:** this spec recommends
  (research-backed, not silently assumed) treating point/spot-light
  shadows as an explicit non-goal deferred to a fast-follow milestone
  rather than part of M9's core scope. This is a scope-boundary
  recommendation the architect is comfortable defending (see
  research.md Question 3) but, per this project's "roadmap changes must
  be documented, never silently reordered" rule, should be explicitly
  confirmed by the human before `ROADMAP.md`/`PROJECT_STATUS.md` reflect
  it as settled (not blocking *this* spec's directional-CSM work, which
  is unaffected either way).
- Everything else in this spec (CSM technique, cascade count, PCF vs.
  VSM/ESM/PCSS, bias technique) is a research-backed recommendation the
  architect is comfortable defending without further human input,
  consistent with this project's "research before asking" rule
  (AGENTS.md Section 8).

## Acceptance criteria

- A 4-cascade shadow map texture array (2048x2048 per layer) is rendered
  once per frame via a new depth-only render-graph pass, correctly
  scheduled (barriers) before the main color pass, with plausible
  per-cascade depth content (near cascades tightly framing nearby geometry,
  far cascades covering the full visible range). The originally required
  RenderDoc inspection of that ordering and depth content is explicitly
  waived by the 2026-10-12 amendment above; no capture is claimed.
- The fragment shader correctly selects a cascade per-fragment and
  produces a soft (3x3 PCF), correctly biased shadow factor — verified
  by: (a) visual correctness (`samples/lighting_demo`'s ground plane and
  sphere grid show geometrically correct shadows that move consistently
  with the directional light direction and camera position, no visible
  acne, no significant peter-panning), and (b) a before/after toggle
  screenshot pair (shadows on vs. off) for the milestone's baseline
  record.
- `samples/lighting_demo` runs with shadows enabled by default, ground
  plane + sphere grid receiving/casting cascaded shadows, confirmed via
  a real-hardware run + screenshot/RenderDoc capture, zero Vulkan
  validation warnings.
- `samples/pbr_demo`, `samples/textured_mesh_demo`, `samples/
  triangle_demo` continue to build and run without regression (none of
  them opt into shadow sampling — confirmed not to require it, tracked
  as a task if any incidental shared-shader change affects them).
- Unit tests added per R8; `aurore_tests` remains green with no
  regressions.
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete
  (not part of this spec-authoring pass).
