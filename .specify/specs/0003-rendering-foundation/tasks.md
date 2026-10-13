# Tasks: 0003 — Rendering Foundation (M3)

Status: COMPLETE — historical as-delivered milestone; see dated scope amendment below and tasks.md for evidence (reconciled 2026-10-06).

**Scope amendment (2026-10-06):** spec.md R7 now records the standard
vertex attributes delivered by T010. BDA vertex pulling remains deferred;
T015's closure is as-delivered, not proof of the original R7. No new
historical approval or validation run is asserted.

- [x] T001 — Human decision (2026-08-25): Q1 -> adopt stb_image. Q2 ->
      classic Descriptor Indexing (Vulkan 1.2 core), not
      VK_EXT_descriptor_heap. Q3 -> first textured mesh is a cube.
      `vcpkg.json` updated accordingly.
- [x] T002 — `engine/rhi`: add device-feature verification (R5) —
      `vkGetPhysicalDeviceFeatures2` check for descriptorIndexing,
      shaderSampledImageArrayNonUniformIndexing,
      descriptorBindingVariableDescriptorCount, runtimeDescriptorArray,
      bufferDeviceAddress, dynamicRendering, synchronization2 — before
      `vkCreateDevice`, with a clear fatal log naming any missing
      feature. Fixes the M2 audit gap.
- [x] T003 — `engine/rhi/vulkan`: bindless descriptor pool + layout +
      single update-after-bind descriptor set (one combined
      image/sampler binding, variable count, generous upper bound).
- [x] T004 — `engine/rhi/vulkan`: 2D texture creation + upload path
      (extend `vulkan_resources.cpp`'s existing staging pattern) using
      stb_image for decode; write the loaded texture into descriptor
      slot 0.
- [x] T005 — `engine/render_graph`: define public interface headers
      (graph, pass, resource types) per plan.md. RHI types only, no
      Vulkan headers/types (mirrors ADR-0003's rule for the RHI
      itself).
- [x] T006 — `engine/render_graph`: topological sort + barrier-schedule
      compilation, reusing M2's `ResourceState -> (stage, access,
      layout)` translation logic (no reimplementation).
- [x] T007 — `engine/render_graph`: execution/playback — place
      precomputed barriers via the RHI's existing sync API, invoke
      each pass's recorded callback in sorted order.
- [x] T008 — `engine/render_graph`: transient depth-stencil resource
      management (allocate on swapchain-size change, not per frame).
- [x] T009 — `engine/core`: minimal `Camera` type (view + perspective
      projection matrices), RHI-free.
- [x] T010 — Hardcode cube mesh data (24 vertices with position+UV, 36
      indices) and upload via the existing vertex/index buffer path
      (standard vertex attributes used; buffer-device-address
      vertex-pulling (R7) deferred — see plan.md "as built").
- [x] T011 — `shaders/`: hand-write + compile `textured_mesh.vert` /
      `textured_mesh.frag` (samples the bindless texture array via
      `nonuniformEXT`, applies camera view-projection via push
      constant) to SPIR-V via `glslc`; check in source + `.spv`.
- [x] T012 — Wire everything into a new sample
      (`samples/textured_mesh_demo`), using the M1 `Application` loop:
      build the render graph each frame (color+depth pass, present
      sink), execute it.
- [x] T013 — Unit tests for render-graph logic (topological sort,
      barrier-schedule derivation) given a hand-built pass/resource
      list — GPU-independent, runs in CI. 4 new tests added
      (reordering, no-redundant-barrier, the actual M3 two-pass
      scenario, declaration-order tie-break).
- [x] T014 — Manual validation: ran the sample, confirmed zero Vulkan
      validation warnings, captured one frame in RenderDoc
      (`docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc`),
      confirmed clean shutdown (no leaked objects). Textured cube
      renders correctly with per-face UV mapping and correct depth
      occlusion.
- [x] T015 — Convergence pass: code vs spec.md/plan.md. Updated
      `PROJECT_STATUS.md`, `FEATURES.md` (F0301-F0307 marked done),
      `MILESTONES.md` (M3 exit criteria), `docs/technical-debt.md`
      (TD-0002, bindless slot reuse hazard), `plan.md` as-built notes
      (including the present-barrier-ownership deviation from the
      original plan wording). M3 closed.

Tasks are intentionally small and dependency-ordered per AGENTS.md
Section 2. Do not start T002+ until T001 is resolved (it already is).
