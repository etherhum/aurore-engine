# Research: 0009 — Shadows (M9, Phase 8b: shadow mapping)

Scope reminder: this research is for Phase 8b — shadow mapping for the
engine's existing directional + point lights (M8). Per `ROADMAP.md`'s
2026-08-27 split wording ("cascaded shadow maps for the directional
light, classic shadow maps for point/spot lights — exact technique(s)
researched/decided in Phase 8b's own spec"), both light types are
in-scope for research; this document also researches whether both should
be *implemented* in M9 or split further (Question 3).

## Question 1 — Cascade count, split scheme, and light-space matrix
stabilization for the directional light

Priority-ordered sources consulted: Microsoft's official "Cascaded
Shadow Maps" documentation (docs.microsoft.com / learn.microsoft.com,
D3D-focused but API-agnostic technique — the canonical public reference
for the practical split scheme); NVIDIA GPU Gems 3, Chapter 10 "Parallel-
Split Shadow Maps on Programmable GPUs" (Zhang, Sun, Nguyen — peer-
reviewed/industry-reference, introduces the log/uniform blended split
formula); Real-Time Rendering, 4th edition (Akenine-Möller, Haines,
Hoffman — Section 7.6 "Cascaded Shadow Maps") as an academically
cross-checked secondary source; Filament's official documentation
(cascaded shadow maps section, actively maintained 2026 open-source
reference implementation) for a modern, shipped-engine cross-check.

**Finding, converging across all of the above:**
- **Cascade count:** every source converges on 3-4 cascades as the
  practical sweet spot for real-time use — enough to keep near-camera
  shadow resolution acceptable without the diminishing-returns/
  performance cost of more cascades (each cascade is a full depth-only
  render pass over scene geometry). Filament's default is 4; Microsoft's
  reference implementation demonstrates 4; GPU Gems 3's own examples use
  4.
- **Split scheme:** a pure logarithmic split (each cascade's far distance
  is a constant multiple of the previous) allocates too little depth
  range to distant cascades relative to typical camera near/far
  parameters used in practice, while a pure uniform (linear) split wastes
  resolution on distant cascades that cover an enormous world-space area
  per texel. The **practical split scheme** (Zhang et al., GPU Gems 3
  Ch. 10) blends both: `split_i = lambda * log_split_i + (1 - lambda) *
  uniform_split_i`, with `lambda` typically 0.5 (a documented, commonly
  used default in every source above, not something Aurore needs to
  re-derive).
- **Stabilization:** naively recomputing each cascade's tight-fitting
  orthographic frustum every frame causes visible shimmering/swimming as
  the camera moves (the light-space projection's texel grid shifts by a
  sub-texel amount frame to frame). The standard fix (documented
  identically by Microsoft's CSM doc and GPU Gems 3): snap the light-space
  view-projection's translation to whole shadow-map texel increments
  ("texel snapping"), and use a fixed, camera-independent bounding sphere
  per cascade (rather than a tighter but rotation-sensitive AABB) so the
  cascade's world-space size doesn't change as the camera rotates.

**Decision:** `kCascadeCount = 4`, practical split scheme with
`lambda = 0.5`, each cascade's light-space projection built from its
frustum corners' bounding sphere (not a rotation-sensitive tight AABB),
with texel-snapping applied to the light-space view matrix's translation
before computing the final view-projection matrix — both cited
stabilization techniques adopted together (this is the standard combined
approach, not a novel combination requiring separate justification).

**Rejected alternatives:**
- 2 cascades: simpler (half the shadow-pass render cost), but visibly
  worse near/far resolution tradeoff — rejected because Aurore's existing
  samples already show geometry across a wide depth range (`pbr_demo`'s
  sphere grid, `lighting_demo`'s orbiting lights) where 2 cascades would
  produce an obviously blocky near cascade or an obviously low-resolution
  far cascade; 4 is the documented sweet spot with no source recommending
  fewer for a general-purpose engine.
- Pure logarithmic or pure uniform split (no blending): each individually
  documented as strictly worse than the blended practical scheme by every
  source above — rejected, not a close call.
- No stabilization (recompute each cascade's frustum from scratch every
  frame, tightest-fitting AABB): simpler to implement, but every source
  explicitly documents the resulting shimmer as a shipped-game-quality
  defect, not an acceptable tradeoff — rejected.

## Question 2 — Filtering (softening) and bias (acne/peter-panning)
technique

Priority-ordered sources: Microsoft's "Common Techniques to Improve
Shadow Depth Maps" (learn.microsoft.com, the canonical public reference
for combined slope-scaled-bias + normal-offset technique, still the
standard reference cited by later engines); Real-Time Rendering, 4th
edition, Section 7.5 ("Percentage-Closer Filtering") and 7.4 ("shadow
acne"/"peter-panning" terminology and causes); NVIDIA's original PCF
paper (Reeves, Salesin, Cook, "Rendering Antialiased Shadows with Depth
Maps," SIGGRAPH 1987 — the foundational PCF technique, still the
standard baseline filtering approach 39 years later); Filament's official
documentation (PCF + normal-offset bias, actively maintained reference
implementation) as a modern shipped-engine cross-check.

**Finding:**
- **Filtering:** PCF (sample the shadow map at N neighboring texels with
  hardware depth-comparison samplers, average the binary in/out-of-shadow
  results) is the industry-standard baseline softening technique,
  universally supported by every source above and by Vulkan's native
  `VK_COMPARE_OP_LESS`-mode combined image samplers (no extra shader math
  needed for the comparison itself — the sampler hardware does it). A
  3x3 kernel (9 taps) is the most commonly cited "reasonable default"
  across all sources — soft enough to visibly reduce aliasing at shadow
  edges without the cost of a larger (5x5+) kernel or the added
  complexity of Poisson-disk/rotated-kernel sampling (a refinement noted
  by Real-Time Rendering as reducing banding further, but not required
  to demonstrate correct shadow mapping).
- **Bias / acne / peter-panning:** a constant depth bias alone
  under-corrects surfaces nearly parallel to the light (grazing angles)
  and over-corrects surfaces facing the light directly, so Microsoft's
  reference (and Real-Time Rendering's independent treatment) both
  recommend **slope-scaled bias**: `bias = max(bias_max * (1 -
  dot(N, L)), bias_min)`, scaling the bias by how oblique the surface is
  to the light. This alone can still cause visible "peter-panning"
  (shadows detaching from their casters) at large bias values, which the
  same sources address by adding a **normal offset** — nudging the
  *sampled world position* (not the depth value) along the surface
  normal by a small, resolution-dependent amount before transforming into
  light space, reducing the depth bias needed and therefore the
  peter-panning it would otherwise cause.

**Decision:** 3x3 PCF (9-tap, hardware comparison sampler,
`VK_COMPARE_OP_LESS`) + combined slope-scaled depth bias and normal
offset (both techniques together, per Microsoft's reference — not either
alone).

**Rejected alternatives:**
- VSM/ESM/moment shadow maps: filterable-shadow-map techniques that avoid
  PCF's multi-tap cost by storing filterable moments/exponentials instead
  of raw depth, at the cost of extra shadow-map channels, an extra blur
  pass, and documented light-leaking artifacts in some configurations
  (Real-Time Rendering's own treatment). Rejected: PCF's cost (9 texture
  taps per shadowed fragment) is not a diagnosed bottleneck anywhere in
  this engine yet (no profiling data exists to justify trading simplicity
  for a filterable-but-leak-prone alternative) — same anti-speculative-
  optimization precedent as rejecting async compute in M8.
- PCSS (percentage-closer soft shadows, variable penumbra based on
  blocker search): produces more physically plausible penumbrae (wider
  shadows further from the caster) but requires an additional blocker-
  search pass and a light-size parameter per light — a meaningfully
  larger scope addition for a refinement not required to prove the core
  CSM/PCF/bias mechanism works. Rejected for M9, revisit only if a future
  milestone's visual bar specifically calls for variable-penumbra
  shadows.
- Bias-only (no normal offset), or normal-offset-only (no slope-scaled
  bias): every source treats these as a documented combined technique,
  not independent alternatives — using only one is documented to leave
  either acne or peter-panning uncorrected in exactly the cases the other
  half addresses. Rejected as leaving a known, avoidable defect.

## Question 3 — Should point/spot-light shadows be implemented in M9, or
deferred?

This is the one point in this spec explicitly flagged for a real
recommendation rather than defaulting to a prior pattern without
justification (per the task brief). Both directions were seriously
considered.

**Case for including point-light shadows in M9** (mirrors `ROADMAP.md`'s
literal Phase 8b wording, which mentions "classic shadow maps for
point/spot lights" alongside CSM): `samples/lighting_demo` (M8) already
has 32 animated point lights — a shipped-quality-bar-reduction argument
could be made that unshadowed point lights alongside a shadowed
directional light looks visually inconsistent, and the omission is
conspicuous in a sample built specifically to showcase multi-light
behavior.

**Case for deferring point-light shadows to a fast-follow milestone**
(the recommendation adopted here):
- **Concrete added scope, not a small extension.** Point-light shadows
  require an omnidirectional shadow-map representation — either a cube
  map (6 faces, 6 depth renders per shadow-casting point light per
  frame) or a single 2D "cube-atlas"/paraboloid-mapping alternative (both
  documented in Real-Time Rendering 4th ed., Section 7.7, and in
  Microsoft's "Point Light Shadows" reference material) — plus
  cube-map-specific depth handling (linear distance-based depth rather
  than the perspective-projection depth CSM uses, since a single depth
  value per cube face doesn't linearly correspond to "distance from
  light" the way it does for a single directional/spot frustum). This is
  a **second, materially different rendering technique**, not a
  parameterization of the CSM work above.
- **Multiplied render cost with no diagnosed need.** Even one
  shadow-casting point light costs 6 additional depth passes per frame
  (vs. CSM's 4 total, shared across the *one* directional light in the
  whole scene); `lighting_demo` has 32 point lights — shadow-casting all
  of them is obviously infeasible without a "which lights actually cast
  shadows" selection policy that does not exist anywhere in this engine
  (no importance/distance-based shadow-caster selection has ever been
  designed). Building that policy well is itself non-trivial scope, and
  building it *badly* (e.g. "first N lights always cast shadows") would
  be exactly the kind of speculative, unvalidated engineering this
  project has repeatedly rejected (Phase 4b, async compute in M8,
  `VK_EXT_descriptor_heap` in M3).
- **No concrete scene need yet.** Identical reasoning to the Phase 4b
  streaming deferral and M8's async-compute rejection: there is no real
  scene (Phase 9/10 not started) whose point lights need to cast shadows
  for a specific, diagnosed visual/gameplay reason today. `lighting_demo`
  exists to *demonstrate* the lighting/culling mechanism, not to
  represent a real game scene requiring shadow-casting point lights.
- **Precedent fit.** This project has split exactly this shape of
  problem twice already (Phase 4/4b: resource lifetime correctness vs.
  streaming: "the former is a real, diagnosed dependency... the latter
  has no concrete use case yet"; Phase 8/8b: multi-light storage/culling
  vs. shadows: "each substantial enough to warrant their own scoped
  milestone"). Directional CSM alone is already a substantial body of
  work (new depth-only RHI/render-graph capability, cascade math,
  filtering, bias) fully justifying its own milestone; point-light
  shadows are a comparably-sized second body of work with a materially
  different technique and no diagnosed need yet.

**Decision (recommended, pending human confirmation per spec.md's Open
Questions): defer point/spot-light shadow casting to a fast-follow
milestone.** M9's core scope is directional-light CSM only. This is
presented as a clear recommendation, not a silent scope cut —
`ROADMAP.md`'s Phase 8b wording anticipated both; this research
concludes (with the reasoning above) that splitting them, as this
project has done twice before for structurally similar reasons, is the
better engineering call, and asks the human to confirm it explicitly
(spec.md "Open questions") before `PROJECT_STATUS.md`/`ROADMAP.md`
formally reflect it — this does not block starting M9's directional-CSM
implementation once the RHI approval gate (Question 4 below) is cleared,
since the two are independent decisions.

## Question 4 — Does the RHI have depth-only offscreen rendering already?

**No.** Verified directly against the codebase (not assumed):
- `engine/rhi/vulkan/src/vulkan_command_list.cpp`'s `begin_rendering()`
  hardcodes `rendering_info.colorAttachmentCount = 1` and always binds
  `swapchain_image_view_` as the color attachment; viewport/scissor are
  derived from the command list's own `extent_` (the swapchain's
  current extent) with no parameter to override it.
- `engine/rhi/include/aurore/rhi/types.hpp`'s `ImageDesc` has no
  array-layer field (`width`/`height`/`format`/`usage`/`memory` only) —
  every RHI image is implicitly one 2D layer.
- `engine/rhi/include/aurore/rhi/pipeline.hpp`'s `GraphicsPipelineDesc`
  requires `color_attachment_format`; `engine/rhi/vulkan/src/
  vulkan_device.cpp` even auto-defaults it to the swapchain's own format
  when left `Undefined` — there is no path today to create a graphics
  pipeline with zero color attachments.

This is a **new, larger RHI/render-graph capability gap** than M8's
compute-pipeline gap (which needed only a new pipeline *type* reusing
100% of the existing descriptor/image infrastructure). Shadow mapping
needs: (a) an image-array-capable `ImageDesc`, (b) a depth-only
rendering mode independent of the swapchain's extent/format, (c)
render-graph support for a pass writing one layer of an array resource
and a later pass reading the whole array as a sampled texture-array, (d)
sampler support for hardware PCF comparison sampling
(`VK_COMPARE_OP_LESS`) — not currently exposed anywhere in the RHI's
sampler-adjacent code (textures are currently sampled via the fixed
bindless-descriptor-array default sampler set up in M3, with no
per-texture sampler-parameter override).

**This is flagged, per AGENTS.md Section 7, as a new-public-API /
architecture-adjacent point requiring human approval before
implementation** — see spec.md's "Architecture decision requiring human
approval" section for the exact framing.

**Rejected alternative — render each cascade as a full-screen-sized
separate 2D image (no array), 4 separate `ImageHandle`s instead of one
4-layer array:** technically avoids adding an `array_layers` field to
`ImageDesc`, but (a) requires 4 separate bindless-descriptor-array
entries and 4 separate sampler declarations in the shader instead of one
`texture2DArray`/`sampler2DArrayShadow`-equivalent binding, needlessly
complicating the fragment shader's cascade-selection code (indexing into
4 named samplers via a branch instead of one array index); (b) does not
generalize to the point-light fast-follow's likely cube-map-array need
later, wasting the investment; (c) is not how any researched source
(Microsoft, Filament, GPU Gems 3) represents cascades — all use a single
depth texture array. Rejected in favor of the array approach as the
correct, standard representation.

## Prior art referenced

- Microsoft, "Cascaded Shadow Maps" (learn.microsoft.com) — canonical
  public reference for the practical split scheme and cascade
  stabilization (texel snapping, bounding-sphere framing).
- Microsoft, "Common Techniques to Improve Shadow Depth Maps"
  (learn.microsoft.com) — canonical reference for combined slope-scaled
  bias + normal offset.
- Cem Yuksel / standard graphics literature and NVIDIA GPU Gems 3,
  Chapter 10, "Parallel-Split Shadow Maps on Programmable GPUs" (Zhang,
  Sun, Nguyen) — peer-reviewed/industry-reference source for the
  log/uniform blended practical split formula.
- Akenine-Möller, Haines, Hoffman, "Real-Time Rendering", 4th edition,
  Sections 7.4-7.7 — cross-checked academic reference for acne/
  peter-panning terminology, PCF, PCSS, VSM/ESM tradeoffs, and
  omnidirectional (point-light) shadow techniques.
- Reeves, Salesin, Cook, "Rendering Antialiased Shadows with Depth Maps",
  SIGGRAPH 1987 — foundational PCF paper.
- Google Filament, official documentation — modern, actively maintained
  (2026) open-source reference implementation cross-check for cascade
  count, PCF, and normal-offset bias defaults.
- This project's own prior ADRs/decisions cited as precedent for scope
  discipline: Phase 4/4b split, Phase 8/8b split, M8's async-compute
  rejection, `VK_EXT_descriptor_heap` rejection (spec 0003).
