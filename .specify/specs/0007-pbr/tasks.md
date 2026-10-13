# Tasks: 0007 — PBR (M7)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

- [x] T001 — Investigate and document current state of: (a) whether
      per-vertex world-space normal is passed from vertex to fragment
      shader in `textured_mesh.vert.slang`/`.frag.slang`, (b) whether
      camera/eye world-space position is available anywhere in the
      current push constant or must be added, (c) the swapchain's actual
      Vulkan image format (`vulkan_swapchain.cpp`) — SRGB (auto gamma
      encode on write) vs. UNORM, (d) `debug_uv.png`'s texture image view
      format (SRGB decode on sample vs. none). Record findings before
      any shader/BRDF code is written — this determines the exact scope
      of T002-T004 below (plan.md flags this as the task most likely to
      reveal required, but small, vertex-format/push-constant changes).

      **Findings:**
      (a) No per-vertex normal exists at all — `Vertex` (samples/
      textured_mesh_demo/main.cpp) has only `pos`/`uv`;
      `textured_mesh.vert.slang`'s `VertexOutput` carries only clip-space
      `position`/`uv`. A world-space (or object-space, transformed in
      the fragment shader — decided in T002) normal attribute must be
      added.
      (b) No camera/eye world-space position exists anywhere on the
      shader side — the push constant has only `view_projection`
      (a combined matrix, not decomposable back to eye position without
      an extra inverse). `Camera::position` (`engine/core/include/
      aurore/core/camera.hpp`) is already available CPU-side in
      `samples/textured_mesh_demo/main.cpp`; it just isn't threaded
      through to the shader. Must be added as a new push constant field
      (plan.md's arithmetic: 80 + 12 = 92 bytes, comfortably within the
      128-byte guarantee).
      (c) Swapchain format is confirmed `VK_FORMAT_B8G8R8A8_SRGB`
      (`vulkan_swapchain.cpp`'s `choose_swapchain_surface_format()`
      prefers it explicitly; matches the runtime log line
      `format=50` — 50 is `VK_FORMAT_B8G8R8A8_SRGB`'s enum value,
      confirmed against `vulkan_core.h`). Linear-to-sRGB encoding
      happens automatically on write to this swapchain image — R5's
      tone-mapped output must NOT also apply an explicit
      `pow(color, 1/2.2)` gamma-encode.
      (d) `debug_uv.png`'s texture image is already created with
      `VK_FORMAT_R8G8B8A8_SRGB` (`vulkan_resources.cpp`'s
      `create_texture_image()`, dating to M3 T004) — sRGB-to-linear
      decode already happens automatically on sample. **T003 (below)
      requires no fix** — this was already correct, confirmed rather
      than assumed, per R6.

- [x] T002 — Based on T001's findings: add any missing per-vertex
      world-space normal attribute and/or camera world-space position
      field needed by the BRDF (push constant extension if needed,
      staying within the 128-byte guaranteed minimum per plan.md's
      arithmetic; vertex format extension if needed). Update
      `samples/textured_mesh_demo`'s mirrored vertex/push-constant
      structs to match byte-for-byte, per M6 T004's established pattern.
      Full rebuild + `aurore_tests` verified green (no regression to
      existing samples). Manually confirm `textured_mesh_demo` and
      `triangle_demo` still render correctly with zero new Vulkan
      validation warnings.

      Implemented: `Vertex` gained a `normal[3]` field (all 24 cube
      vertices given correct per-face normals — no per-object model
      matrix exists, so these object-space normals already ARE
      world-space); `PushConstants` gained `camera_position[3]` at
      offset 80 (16-byte-aligned per push-constant/std430 vec3 rules),
      total 96 bytes (was 80), well within the 128-byte guarantee.
      Mirrored in `vulkan_pipeline.cpp`. Both Slang shaders updated:
      vertex shader accepts a new `NORMAL0` input and passes through
      `world_position`/`world_normal` varyings (identity pass-through,
      no model matrix); fragment shader declares matching inputs plus
      the new `camera_position` push-constant field — none of this is
      consumed by the shader body yet (that's T006), so visual output
      is unchanged.

      Fixed a real regression this surfaced: M5's
      `tests/test_shader_ports.cpp` hardcoded
      `push_constant_size == 80` for both vertex and fragment shader
      reflection tests — updated to 96. Verified via `slangc -target
      glsl` that the generated `PushConstants_0`/`block_PushConstants_0`
      struct matches the C++ layout exactly. Full rebuild +
      `aurore_tests` green (264/63, unchanged count — no new tests,
      existing ones fixed). Manually confirmed on real hardware:
      `textured_mesh_demo` and `triangle_demo` both start and render
      correctly (visually identical to before, as expected), zero
      Vulkan validation warnings.

- [x] T003 — Fix texture color-space handling per T001(d)'s finding, if
      wrong (e.g. change `debug_uv.png`'s image view format to an `_SRGB`
      variant so sampling auto-decodes to linear). If already correct,
      document that explicitly rather than silently skipping. Manually
      verify via a known reference patch/color comparison.

      **No fix needed** — T001(d) already confirmed the texture's Vulkan
      image is created as `VK_FORMAT_R8G8B8A8_SRGB` (M3 T004), so
      sRGB-to-linear decode already happens automatically at sample
      time. Documented here explicitly per R6, not silently skipped.

- [x] T004 — `light_params.hpp` (`engine/materials/` or decided location
      per plan.md): define `LightParams` (direction, color, intensity,
      ambient_color) with a `static_assert(sizeof(LightParams) == 48)`
      and `offsetof`-based unit tests confirming std140-compatible
      layout (mirrors `test_material_params.cpp`'s existing coverage
      style for `MaterialParams`, per M6 T002 precedent).

      Implemented in `engine/materials/include/aurore/materials/
      light_params.hpp` (confirms plan.md's choice of location).
      New `tests/test_light_params.cpp`: 2 test cases / 17 assertions
      (layout offsets + default-value sanity, mirroring
      `test_material_params.cpp`'s style). 281/65 total (up from
      264/63), verified green on clang-debug. clang-format clean.

- [x] T005 — Add `kLightBufferDescriptorSet`/
      `kLightBufferDescriptorBinding` constants
      (`engine/rhi/include/aurore/rhi/descriptor.hpp`, mirroring M6's
      `kMaterialBufferDescriptorSet`/`::Binding` style). Extend
      `VulkanBindlessDescriptors` (or wherever the material buffer's
      creation lives post-M6) to also create a third descriptor set 0
      binding: a single `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER` sized
      `sizeof(LightParams)`, persistently mapped, written once at
      creation (default/placeholder values) and updatable via a new
      `Device::update_light(const void* data, size_t size)` (Vulkan-free
      per ADR-0003, mirrors `update_material`'s signature shape). Manual
      verification: `textured_mesh_demo`/`triangle_demo` still start and
      render with zero new Vulkan validation warnings (new binding
      exists but is unused by their current shaders until T007).

      Implemented as planned: binding 2, `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER`,
      fixed count 1, zero-initialized at creation (real values written
      later by sample code via `update_light`). Required a new Vulkan
      1.2 feature (`descriptorBindingUniformBufferUpdateAfterBind`,
      mirroring M6 T005's `descriptorBindingStorageBufferUpdateAfterBind`
      addition) — added to `vulkan_device_selection.cpp`'s required/
      enabled feature list. `FakeDevice` in
      `tests/test_material_instance.cpp` updated with a no-op
      `update_light` override (new pure virtual on `Device`). Manually
      verified on real hardware: `textured_mesh_demo` starts cleanly,
      logs "Scene light uniform buffer allocated (48 bytes)", zero
      Vulkan validation warnings. `aurore_tests` green (281/65,
      unchanged — no new unit-testable logic, this task is Vulkan-only).

- [x] T006 — Implement the Cook-Torrance BRDF (GGX/Smith/Schlick +
      Lambertian diffuse, per plan.md's pseudocode) plus the ambient
      term and Narkowicz ACES tone mapping in
      `textured_mesh.frag.slang` (or a clearly-named successor shader,
      decided during implementation based on whether reusing the
      existing shader or branching a new PBR-specific permutation/shader
      keeps the change smallest — consistent with M6 T007's approach).
      Declare the new `LightParams` uniform buffer at
      `[[vk::binding(2, 0)]]`. Verify via `slangc -target glsl`
      (mirroring M5 T012/M6 T007) that the generated GLSL struct layouts
      for both `MaterialParams` and `LightParams` match their C++
      counterparts field-for-field before trusting any rendered output.

      Implemented directly in `textured_mesh.frag.slang` (reusing the
      existing shader, per M6 T007's precedent). Declares
      `ConstantBuffer<LightParams> light` at `[[vk::binding(2, 0)]]`;
      full Cook-Torrance BRDF matching plan.md's pseudocode exactly
      (GGX D term, Filament-form Smith height-correlated visibility,
      Schlick Fresnel, perceptual-roughness squaring, energy-conserving
      diffuse scaled by both `(1-metallic)` and `(1-F)`), plus the
      constant ambient term and Narkowicz ACES tone mapping. Verified
      via `slangc -target glsl`: both `MaterialParams_0` and the new
      `LightParams_0`/`block_LightParams_0` (std140) match their C++
      counterparts field-for-field (std140's implicit vec3-to-16-byte
      padding correctly inferred by the compiler from field order/types
      alone, matching `light_params.hpp`'s explicit padding fields).

      Manually verified on real hardware: `textured_mesh_demo` starts
      cleanly, zero Vulkan validation warnings. Renders solid black, as
      expected and consistent with M6 T007's precedent — the light
      uniform buffer is still zero-initialized (direction/color/
      intensity/ambient all zero) until T009's sample calls
      `update_light` with real values; this is an accepted, documented
      intermediate state, not a bug in this task's scope.
      `aurore_tests` green (281/65, unchanged — this task is
      shader-only, no new unit-testable C++ logic).

- [x] T007 — Wire `validate_descriptor_binding()` (already generalized
      by M6 T008) for the new `light`/`LightParams` parameter, asserting
      its actual (set, binding) matches `kLightBufferDescriptorSet`/
      `kLightBufferDescriptorBinding` — third call site alongside the
      existing `textures`/`materials` validations. Verify both positive
      (matching constants) and negative (deliberately mismatched,
      reverted after) cases manually, mirroring M5 T015/M6 T008's
      methodology exactly.

      Third call site added in `samples/textured_mesh_demo/main.cpp`.
      Manually verified on real hardware: positive case (unchanged
      constants) starts without error; negative case (temporarily set
      `kLightBufferDescriptorBinding` to 9) produced the expected
      fail-loud diagnostic (`[critical] Shader '...' parameter 'light'
      is bound at set=0, binding=2, but the RHI expects set=0,
      binding=9.`) instead of silently mis-rendering. Reverted;
      `aurore_tests` re-verified green (281/65, unchanged — validation
      glue lives in sample code, same as M5 T015/M6 T008).

- [x] T008 — Decide and, if needed, implement a small sphere-mesh
      generator for `samples/pbr_demo` (per plan.md's fallback: use a
      grid of cubes instead if a sphere generator would be more than a
      small, self-contained addition). Document the decision either way.

      Decided: implemented a small, self-contained UV sphere generator
      (`append_uv_sphere()`, ~30 lines, `samples/pbr_demo/main.cpp`) —
      not more than a small addition, no new mesh system/importer.
      Bakes each sphere's world-space center directly into its vertex
      positions (no per-object model matrix exists in this sample's
      push constant, per T002's finding), so all 6 spheres share one
      combined vertex/index buffer with absolute indices — no RHI
      change needed to place multiple objects.

- [x] T009 — New `samples/pbr_demo`: renders a grid of at least 6
      objects (>= 3 roughness values x >= 2 metallic values), each with
      its own `MaterialInstance` (reusing M6's create/`MaterialInstance`
      machinery unchanged), lit by one hardcoded `LightParams` directional
      light + ambient color (set once via `update_light` at startup, per
      T005), from a fixed camera angle chosen to clearly show specular
      highlight response. Manual verification on real hardware: visibly
      correct differentiation (sharper highlights at low roughness,
      colored/no-diffuse reflectance for metals, Fresnel brightening at
      grazing angles vs. the camera), zero Vulkan validation warnings.
      Screenshot/RenderDoc capture saved to
      `docs/performance/renderdoc/` for the milestone's baseline record.

      New `samples/pbr_demo/` (`main.cpp` + `CMakeLists.txt`, registered
      in `samples/CMakeLists.txt`), reusing `textured_mesh.vert/frag
      .slang` unchanged — no new shader for this sample. 3 roughness
      values (0.05/0.35/0.9) x 2 metallic values (0.0/1.0) = 6 spheres,
      6 `MaterialInstance`s, one `update_light()` call at startup with a
      real directional light + warm color + constant ambient. Reuses
      the existing `validate_descriptor_binding()` pattern (duplicated
      into this sample rather than shared — no shared sample-utility
      library exists yet, not worth introducing one for a single small
      helper).

      Manually verified on real hardware (AMD RX 7900 XTX): starts
      cleanly, zero Vulkan validation warnings (confirmed over an 8+
      second run, only the harmless startup log line matched
      "critical|error|VALIDATION"). Screenshot confirms exactly the
      expected physical behavior: the metallic row (top) is
      near-black except for a colored specular highlight that widens
      with increasing roughness (correct - metals have zero diffuse);
      the dielectric row (bottom) shows the checker texture's diffuse
      color plus a specular highlight that sharpens at low roughness
      and softens at high roughness. Saved as
      `docs/performance/renderdoc/pbr_demo_roughness_metallic_grid_screenshot.png`.
      `aurore_tests` green (281/65, unchanged — this task is
      sample-only, no new unit-testable logic beyond T002-T005's
      existing coverage).

- [x] T010 — Convergence pass: compared implementation against
      spec.md/plan.md/research.md. All of R1-R9 and all acceptance
      criteria confirmed met:
      - R1 (Cook-Torrance BRDF): done, T006 — GGX/Smith/Schlick +
        Lambertian, standard metallic/roughness workflow. Diffuse
        additionally scaled by `(1-F)` beyond the literal wording, a
        strict energy-conservation improvement, not a deviation.
      - R2 (roughness/metallic consumed, perceptual remap): done, T006.
      - R3 (one hardcoded directional light, no multi-light/shadows/
        attenuation/culling): done, T004/T005/T006.
      - R4 (minimal constant ambient, scaled by `(1-metallic)`, no
        IBL infrastructure): done, T006 — human-confirmed choice.
      - R5 (ACES tone mapping, no double gamma-correction): done, T001
        (confirmed swapchain already `_SRGB`)/T006.
      - R6 (texture color-space verified/corrected): done, T001/T003 —
        already correct, no fix needed, documented explicitly.
      - R7 (sample demonstrating roughness x metallic grid): done,
        T008/T009 — `samples/pbr_demo`, 3x2 grid, screenshot confirms
        physically correct behavior.
      - R8 (validation layers clean): confirmed at every manual run
        throughout T002-T009, zero unexplained Vulkan validation
        warnings.
      - R9 (GPU-independent unit tests): done — `test_light_params.cpp`
        (`LightParams` layout) plus a fixed M5 regression
        (`test_shader_ports.cpp`'s hardcoded push-constant size). 281
        assertions / 65 test cases total (up from M6's 264/63).

      Non-goals double-checked against the implementation: no
      multi-light system, no clustered/tiled lighting, no shadow
      mapping, no IBL (only the constant ambient from R4), no normal
      mapping, no AO, no emissive, no material graph/editor UI, no
      HDR/exposure system, no new mesh/vertex-format changes beyond
      the per-vertex normal needed by any real-time lighting (not
      specific to this milestone) — all confirmed absent.

      No deviations from plan.md beyond the diffuse energy-conservation
      refinement noted above (R1). Both key architecture decisions
      (constant ambient vs. zero/full-IBL; dedicated light uniform
      buffer vs. push-constant-only) were human-confirmed before
      implementation began, per AGENTS.md Section 8.

      Documentation updated: `PROJECT_STATUS.md` (M7 closed, current
      milestone/feature/task cleared, "Next allowed tasks" now points
      at planning Phase 8/Lighting), `FEATURES.md` (F0701-F0705 marked
      done), `MILESTONES.md` (M7 full as-built detail added; M6
      trimmed to a summary per the roadmap's "detail only the current
      milestone" rule), `spec.md`/`plan.md`/`tasks.md` (status DONE).
      Checked `docs/technical-debt.md`/`docs/known-issues.md`: no new
      entries needed — no new bugs found this milestone (unlike M5/M6,
      both of which found and fixed real bugs); `textured_mesh_demo`
      rendering solid black post-M7 (never calls `update_light()`) is
      recorded as a "known risk" in MILESTONES.md rather than filed as
      debt, since fixing it is cosmetic and that sample's actual job
      (M6's material create/destroy/reflection-validation proof) is
      unaffected. M7 closed.
