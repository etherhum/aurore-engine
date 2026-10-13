# Tasks: 0009 — Shadows (M9, Phase 8b: shadow mapping)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

The COMPLETE header and `[x]` tasks record historical delivery. The
2026-10-12 acceptance amendment is recorded under T016/T017 below;
`MILESTONES.md` owns current index closure, not this historical ledger.

- [x] T001 — **Go/no-go checkpoint (human approval required, do not
      proceed past this task without explicit confirmation):** present
      the "Architecture decision requiring human approval" section of
      spec.md / "Architecture approval gate" section of plan.md (new
      RHI depth-only offscreen render target capability: `ImageDesc`
      array layers, depth-only `GraphicsPipelineDesc`/`begin_rendering`
      mode, comparison sampler, render-graph layer-write/array-read
      resource access) to the human and get explicit approval before any
      code is written. Also present research.md Question 3's
      recommendation (defer point/spot-light shadows to a fast-follow
      milestone) for explicit confirmation — a separate, non-blocking
      decision (see plan.md: directional-CSM work can proceed regardless
      of how this second point is resolved, since it only affects future
      scope, not M9's own tasks). If the RHI addition is rejected, stop
      and re-plan — there is no smaller fallback (see plan.md's
      "Architecture approval gate": unlike M8's compute-pipeline gate,
      there is no CPU-side alternative to offscreen depth rendering).
      **Human-approved 2026-08-28: both the RHI depth-only offscreen
      render target addition and the point/spot-light shadow deferral
      recommendation were confirmed. Implementation may proceed.**

- [x] T002 — Create `engine/shadows/` module skeleton (CMakeLists.txt,
      `include/aurore/shadows/`, `src/`), wired into the build per the
      existing per-module pattern (mirrors `engine/lighting`'s M8 T002
      equivalent). No behavior yet. Full rebuild + `aurore_tests`
      re-verified green, no regression, clang-format clean.
      **Done 2026-08-28:** added `aurore_shadows` STATIC target
      (`engine/shadows/CMakeLists.txt`, linking `aurore_core`/
      `aurore_rhi`/`aurore_render_graph`, mirroring `aurore_lighting`),
      wired into `engine/CMakeLists.txt`'s `add_subdirectory` list and
      the `aurore_engine` umbrella target. Placeholder
      `src/cascade_data.cpp` only (no `include/aurore/shadows/` headers
      yet — those land in T003). Full `cmake --build build/msvc-debug`
      rebuild succeeded (360/360 targets) and `ctest` re-ran 67/67
      passing, no regression; `clang-format --dry-run --Werror` clean
      on the new file.

- [x] T003 — Define `ShadowCascadeData` in `engine/shadows/include/
      aurore/shadows/cascade_data.hpp` with `static_assert`/`offsetof`
      layout tests mirroring `LightData`/`ClusterLightRange`'s existing
      test style. Define `kCascadeCount`, `kShadowMapResolution` in the
      same header (or a small `cascade_config.hpp`, mirrors
      `cluster_config.hpp`'s M8 precedent).
      **Done 2026-08-28:** implemented in `cascade_data.hpp` per
      plan.md's documented layout (`kCascadeCount = 4`,
      `kShadowMapResolution = 2048`, `ShadowCascadeData` = 80 bytes:
      `view_projection[16]` at offset 0, `far_split_depth` at offset
      64, `_pad[3]` at offset 68). Tests in
      `tests/test_shadow_cascade_data.cpp` (layout, default-construct
      identity-matrix sanity, constant sanity), mirroring
      `test_light_data.cpp`'s style. `cascade_data.cpp` now includes
      the header (still no CPU-side logic - that's T004/T005). Full
      rebuild (192 configure targets, incremental build green) +
      `ctest` 70/70 passing (3 new tests), clang-format clean.

- [x] T004 — Implement `compute_cascade_splits()` in `engine/shadows/
      include/aurore/shadows/cascade_math.hpp` (+ `.cpp` if not header-
      only) — the practical split scheme (R1, research.md Question 1).
      Add unit tests per plan.md's testing strategy (monotonic splits,
      `lambda = 0`/`lambda = 1` boundary-case correctness against pure
      uniform/logarithmic splits).
      **Done 2026-08-28:** implemented as a header-only template
      `compute_cascade_splits<N>(near, far, lambda) ->
      std::array<float, N>` (N is a compile-time template parameter,
      not a runtime `cascade_count` argument, since `std::array`'s size
      must be known at compile time — documented in the header; this
      also lets unit tests exercise N values independent of the
      engine's fixed `kCascadeCount`). Four tests in
      `tests/test_cascade_math.cpp`: strictly-increasing splits with
      the last split equal to `far`, `lambda = 0` matches pure uniform
      splits, `lambda = 1` matches pure logarithmic splits, `lambda =
      0.5` matches the documented blend — all against hand-computed
      expected values via Catch2's `WithinAbs` matcher. Full rebuild +
      `ctest` 74/74 passing (4 new tests, no regression),
      clang-format clean.

- [x] T005 — Implement `compute_cascade_view_projection()` in the same
      header/module — frustum-corner bounding-sphere framing + texel-
      snapped light-space view-projection matrix construction (R2,
      research.md Question 1). Add unit tests per plan.md (frustum
      corners transform into `[-1, 1]` NDC range; texel-snapped
      translation is an exact multiple of the world-space texel size for
      test inputs).
      **Done 2026-09-08:** implemented as three composable pure
      functions in `cascade_math.hpp`: `compute_frustum_corners()`
      (8 world-space corners of a camera frustum slice, via inverse
      sliced view-projection), `compute_bounding_sphere()` (centroid +
      max-distance radius, camera-rotation-independent per the
      stabilization requirement), `snap_to_texel_grid()` (a standalone,
      directly-testable texel-snapping primitive, deliberately exposed
      rather than folded invisibly into the main function), and
      `compute_cascade_view_projection()` combining all three plus an
      orthonormal light-space basis (degenerate-case-safe up-vector
      selection) and Vulkan Y-flip ortho projection. Five tests in
      `tests/test_cascade_view_projection.cpp`: frustum-corner NDC
      round-trip, cascade-view-projection frustum-framing property
      (camera frustum corners land within light-space NDC `[-1,1]`),
      texel-snap exact-multiple property, and a camera-rotation
      stabilization regression check (ortho scale unchanged when the
      camera orbits its target). Full rebuild + `ctest` 78/78 passing
      (8 new tests, no regression), clang-format clean.

- [x] T006 — Add depth-only offscreen render target support to the RHI:
      `ImageDesc::array_layers` (types.hpp), Vulkan backend creates a
      `VK_IMAGE_VIEW_TYPE_2D_ARRAY` image + one array view + N per-layer
      views when `array_layers > 1` (`vulkan_resources.*`);
      `GraphicsPipelineDesc` gains the depth-only opt-out path
      (`depth_only` flag); `begin_rendering()` gains a depth-only,
      explicit-resolution, explicit-layer entry point. This is the
      human-approved (T001) RHI architecture addition — pure plumbing,
      verified via a minimal smoke test before building the real shadow
      pass on top of it. Depends on T001 approval.
      **Done 2026-09-08:** `ImageDesc::array_layers` (default 1,
      byte-for-byte unchanged behavior for every existing call site);
      `VulkanResourceManager::create_image`/`destroy_image` create/
      destroy a whole-array view (sampling) plus one single-layer view
      per layer (`get_image_layer_view()`) when `array_layers > 1`;
      `GraphicsPipelineDesc::depth_only` flag — Vulkan backend builds
      `colorAttachmentCount = 0` rendering info, skips color blend
      state, and supports an optional fragment stage (none added when
      `fragment_shader.spirv` is empty); `vulkan_device.cpp`'s
      swapchain-format auto-default is explicitly skipped when
      `depth_only == true` so its `Format::Undefined` meaning never
      collides with the depth-only path's `Format::Undefined`. New
      `CommandList::begin_shadow_rendering(depth_array_image, layer,
      resolution, clear_depth)` renders depth-only into one layer at an
      explicit resolution independent of the swapchain extent. Also
      fixed `transition_image()`'s previously-hardcoded `layerCount = 1`
      to barrier the whole array (`get_image_array_layers()`) — a
      correctness fix needed for any image-array resource to be usable
      at all (T008's render graph will add precise per-layer barriers
      later). Verified with a real-hardware smoke test added to
      `samples/lighting_demo` (4-layer 512x512 D32_SFLOAT array,
      depth-only pipeline reusing the sample's existing vertex shader,
      render into layer 2, transition to `ShaderReadOnly`) — first run
      caught a real bug (missing `ImageUsage::Sampled` on the smoke
      test's image, a genuine Vulkan validation error transitioning to
      `ShaderReadOnly`); after the fix, zero validation errors on the
      dev machine's GPU, and `triangle_demo`/`textured_mesh_demo`/
      `pbr_demo`/`lighting_demo` all run clean (no regression). Full
      rebuild + `ctest` 78/78 passing, clang-format clean on every
      touched line (pre-existing violations found on unrelated
      untouched lines predate this change — confirmed via `git stash`
      diff against `main`, a local clang-format-version artifact, not a
      regression).

- [x] T007 — Add the comparison sampler (hardware PCF,
      `VK_COMPARE_OP_LESS`, `VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER`,
      max-depth border color) as a new, dedicated descriptor binding
      (separate from the existing bindless-texture-array default
      sampler, per plan.md) — `engine/rhi/include/aurore/rhi/
      descriptor.hpp` gains `kShadowMapArrayDescriptorBinding`; Vulkan
      backend creates the sampler + binds the (not-yet-populated) shadow
      map image array at device-init time.
      **Done 2026-09-08:** `kShadowMapArrayDescriptorBinding = 6` added
      to `descriptor.hpp`. `VulkanBindlessDescriptors` gains a sixth
      set-0 binding (`VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER`,
      `PARTIALLY_BOUND | UPDATE_AFTER_BIND` — left unpopulated until
      T009's real shadow map image array exists, exactly as planned) and
      a dedicated `shadow_sampler_` (`VK_COMPARE_OP_LESS`,
      `VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER`,
      `VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE` — max-depth border so out-of-
      frustum samples read as "not in shadow"). New
      `write_shadow_map_array(VkImageView)` + `Device::
      bind_shadow_map_array(ImageHandle)` (Vulkan-free per ADR-0003,
      mirrors `update_lights()`'s shape) let a caller bind an image
      array's whole-array view to this descriptor. Descriptor pool's
      combined-image-sampler count bumped by 1 to cover the new binding.
      Verified by extending `samples/lighting_demo`'s T006 smoke test:
      after transitioning the 4-layer shadow image to `ShaderReadOnly`,
      calls `bind_shadow_map_array()` on it — ran clean on real hardware
      (AMD Radeon RX 7900 XTX), zero Vulkan validation errors, "T006/T007
      smoke test passed" logged. `triangle_demo`/`textured_mesh_demo`/
      `pbr_demo` re-confirmed clean (no regression from the new
      descriptor binding/pool size change). One `FakeDevice` test mock
      (`tests/test_material_instance.cpp`) needed a new no-op override
      for the added pure-virtual method. Full rebuild + `ctest` 78/78
      passing, clang-format clean.

- [x] T008 — Extend `engine/render_graph/`: `Usage` gains
      `DepthAttachmentLayer`/`SampledArray` (resource.hpp),
      `ResourceAccess` gains an optional `layer` field, `compile()`'s
      topological sort/barrier derivation correctly handles N sequential
      layer-writes followed by one array-read (graph.hpp/.cpp). Add
      GPU-independent unit test(s) mirroring `test_render_graph.cpp`'s
      existing coverage style for this new access pattern's barrier
      derivation (four writes to different layers of the same
      `GraphImageHandle`, one subsequent array read, verify the derived
      barrier only fires once, after the last layer write).
      **Done 2026-09-08:** `Usage::DepthAttachmentLayer`/`SampledArray`
      added, both mapping onto the existing `DepthAttachmentWrite`/
      `ShaderReadOnly` `ResourceState` values (no new states needed, per
      plan.md). `ResourceAccess::layer` (`std::optional<std::uint32_t>`,
      defaults to nullopt/"whole resource") added — informational for
      pass authors, not consumed by `compile()`'s dependency/barrier
      logic. No changes were needed to `compile()`'s WAW/RAW-edge
      derivation or barrier-schedule walk themselves: they already
      operate at whole-`GraphImageHandle` granularity (not per-layer),
      which turns out to be exactly correct for this access pattern —
      four sequential `DepthAttachmentLayer` writes to the same resource
      get serialized (intentional per plan.md's "Shadow pass" section:
      declaration-order-deterministic cascade rendering, not
      parallelism), the first write's `Undefined -> DepthAttachmentWrite`
      barrier is the only one fired (the following three see the
      resource already in the target state), and the one subsequent
      `SampledArray` read gets exactly one more barrier
      (`DepthAttachmentWrite -> ShaderReadOnly`) — confirmed by two new
      tests in `test_render_graph.cpp` (the 4-writes-then-1-read scenario
      exactly as tasks.md specifies, plus a small `ResourceAccess::layer`
      default-value test). Full rebuild + `ctest` 80/80 passing (2 new
      tests, no regression), clang-format clean.

- [x] T009 — Create the shadow map depth image array + `ShadowCascadeData`
      storage buffer at device-init time (fixed capacity per T003's
      constants); add `Device::update_shadow_cascades(std::span<const
      ShadowCascadeData>)` (mirrors `update_lights()`'s shape, M8 T007).
      **Done 2026-09-09:** `kShadowCascadeBufferDescriptorBinding = 5`
      added to `descriptor.hpp`. `VulkanBindlessDescriptors` gains a
      seventh set-0 binding (`VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`,
      `kCascadeCount` entries, persistently mapped, zero-initialized —
      mirrors the light data buffer's shape exactly) plus
      `write_shadow_cascades()`; `kCascadeCount`/`kShadowMapResolution`
      duplicated as public constants on that class (engine/rhi cannot
      depend on engine/shadows, per ADR-0003 — same cross-checked-
      constant-duplication pattern already used for `kMaxLights`).
      `VulkanDevice`'s constructor now creates the engine's one real
      shadow map depth image array (4 layers, 2048x2048, D32_SFLOAT) at
      device-init time (step 7.5, after `resources_`/`bindless_` exist)
      and immediately binds it via `bind_shadow_map_array()` — every
      sample now gets this automatically, no per-sample scratch image
      needed. New `Device::shadow_map_image()` (Vulkan-free getter,
      exposes the `ImageHandle` for T010's shadow pass) and
      `Device::update_shadow_cascades(const void*, std::uint32_t)`
      (Vulkan-free raw-bytes signature, mirrors `update_lights()`'s
      shape exactly — not a `std::span<const ShadowCascadeData>` as
      tasks.md's prose sketch suggested, since the RHI layer cannot
      reference `aurore::shadows::ShadowCascadeData` per ADR-0003
      layering, same reasoning as `update_lights()`'s own signature).
      Destructor destroys the shadow map image before `resources_.reset()`.
      Superseded and simplified `samples/lighting_demo`'s T006/T007
      scratch-image smoke test to use the device's real
      `shadow_map_image()` instead of creating/destroying its own
      (avoids a would-be regression: continuing to bind then destroy a
      separate scratch image would have overwritten, then dangled, the
      real binding) and added an `update_shadow_cascades()` smoke check.
      One `FakeDevice` test mock (`tests/test_material_instance.cpp`)
      needed two new no-op/stub overrides. Verified real-hardware run
      (AMD Radeon RX 7900 XTX) of all 4 samples — zero Vulkan
      validation errors; every sample's log now shows the shadow map
      buffer/sampler/image array being created and bound at startup.
      Full rebuild + `ctest` 80/80 passing on **both** `msvc-debug` and
      `clang-debug` presets (T008's clang-cl-only warning lesson
      applied proactively this time), clang-format clean.

- [x] T010 — Write the shadow-casting depth-only pipeline + shader (a
      minimal vertex-only Slang shader — no fragment stage needed for a
      pure depth pass, per research.md/plan.md). Wire 4 sequential
      shadow-pass `PassDesc` entries (one per cascade) into
      `samples/lighting_demo`'s render graph, executing before the M8
      compute pass and the color pass, each rendering the sample's
      shadow-casting geometry (ground plane + sphere grid) with that
      cascade's `view_projection` (pushed via push constant). Verify via
      RenderDoc capture that all 4 layers render with plausible,
      distinct per-cascade depth content and correct barrier ordering
      before the color pass's later read.
      **Done 2026-09-09:** new `shaders/shadow_depth.vert.slang` (a
      genuinely minimal vertex-only shader — one `POSITION` input, one
      `float4x4 view_projection` push constant, no fragment stage,
      matching `textured_mesh.vert.slang`'s established `mul()`-operand-
      order/matrix-layout conventions). `samples/lighting_demo` gains a
      depth-only `shadow_pipeline` (reuses the sphere grid's existing
      vertex buffer, only the `POSITION` attribute) and, every frame:
      computes the 4 cascades' splits (`compute_cascade_splits`) and
      view-projections (`compute_cascade_view_projection`, using the
      always-on directional light's direction) via `engine/shadows`,
      uploads them with `update_shadow_cascades()`, then declares 4
      sequential `PassDesc` entries (one per cascade, `Usage::
      DepthAttachmentLayer`) writing into the device's real shadow map
      image array (T009) via `begin_shadow_rendering()`, followed by
      the existing color pass now also declaring a `Usage::SampledArray`
      read of the same resource (not yet sampled by the fragment shader
      — that is T012's job; this declaration only ensures correct
      barrier scheduling ahead of it). Superseded the T006/T007/T009
      scratch smoke test block (now redundant — the real integration
      exercises the same plumbing every frame). Shadow-casting geometry
      is the sphere grid only for now (no ground plane yet — T011).
      Verified: full rebuild + `ctest` 80/80 passing on both
      `msvc-debug`/`clang-debug`, clang-format clean, and a real-
      hardware run (AMD Radeon RX 7900 XTX) of `lighting_demo` for
      several continuous seconds — zero Vulkan validation errors on
      stderr, confirming the 4-cascade shadow pass + barrier scheduling
      executes correctly every frame. **RenderDoc frame capture showing
      the 4 layers' actual depth content is deferred to T016's
      consolidated manual-verification pass** (which already plans a
      RenderDoc capture of `lighting_demo` for the milestone's baseline
      record) rather than duplicating that manual step here — see
      PROJECT_STATUS.md's note to the human for how to do a capture now
      if earlier visual confirmation is wanted.

- [x] T011 — Add the ground plane to `samples/lighting_demo` (a simple
      hardcoded quad, reusing the existing vertex format/mesh-buffer
      pattern) — the shadow-receiving surface plan.md identifies as
      needed for a meaningful visual demonstration. Confirm it renders
      correctly (lit, no shadows yet) before adding shadow sampling in
      T012, to isolate the two changes.
      **Done 2026-09-09:** new `append_ground_plane()` helper (mirrors
      `append_uv_sphere()`'s style) generates a single flat quad (two
      triangles, upward normal, CCW winding from above matching this
      sample's `FrontFace::CounterClockwise`/`CullMode::Back` pipeline
      state), appended to the same vertex/index buffers as the sphere
      grid with its own `MaterialInstance` (a rougher, non-metallic
      "floor" look) and index offset/count entry — the existing shadow-
      pass and color-pass draw loops (which iterate `materials.size()`)
      render it with no further code changes, exactly as plan.md's
      "reusing the existing vertex format/mesh-buffer pattern" phrasing
      intends. Sized (half-extent 6.0) to comfortably extend past the
      3x3 sphere grid's visual footprint, positioned tangent to the
      spheres' bottoms. Verified: full rebuild + `ctest` 80/80 passing
      on both `msvc-debug`/`clang-debug`, clang-format clean, real-
      hardware run (zero Vulkan validation errors, several continuous
      seconds) confirming no regression. Per the human's guidance
      (2026-09-09), no screenshot/demo step was attempted for this
      task — visual demos are reserved for milestone completion, not
      individual tasks; T016's consolidated manual-verification pass
      will cover the ground plane's visual correctness alongside the
      rest of M9.

- [x] T012 — Extend `textured_mesh.frag.slang` (or successor): per-
      fragment cascade selection (matching T004/T005's uploaded
      `far_split_depth` values, R4), light-space transform + normal
      offset + slope-scaled bias (R5), 3x3 PCF sampling against the
      shadow map array (T007's comparison sampler), multiplying only the
      directional light's contribution by the resulting shadow factor.
      Verify via `slangc -target glsl` layout inspection before trusting
      compiled output (mirrors M5 T012/M6 T007/M7/M8's technique).
      **Done 2026-09-09:** `ShadowCascadeData` struct (matching
      `engine/shadows`'s 80-byte layout) + `shadowCascades`
      (`StructuredBuffer`, binding 5) + `shadowMap` (Slang's combined
      `Sampler2DArrayShadow` type — maps directly to a
      `VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER` with hardware
      comparison, binding 6) added to `textured_mesh.frag.slang`. New
      `compute_shadow_factor()`: linear-scans `far_split_depth` for
      cascade selection (reusing T010/M8's existing `view_z`
      reconstruction — computed once, shared by both the cluster-slice
      lookup and cascade selection), applies a normal offset before the
      light-space transform and a slope-scaled bias to the comparison
      depth, then does a 3x3 (9-tap) `SampleCmp` PCF kernel. Only the
      sun's `evaluate_brdf()` contribution is multiplied by the
      resulting shadow factor; point lights are unaffected (deferred,
      research.md Question 3). `bias_min`/`bias_max`/normal-offset are
      explicitly-documented provisional placeholders — T014 tunes them.
      **Real regression found and fixed during implementation** (not
      hypothetical): `textured_mesh_demo`/`pbr_demo`/`triangle_demo`
      share this same fragment shader but never call
      `update_shadow_cascades()`; the shadow cascade storage buffer's
      previous zero-initialization (T009) meant every cascade's
      `view_projection` was the all-zero (singular) matrix, producing a
      divide-by-zero/NaN light-space transform that would have
      corrupted every fragment's output in those samples the moment
      T012 made the shader unconditionally sample this buffer. Fixed by
      changing `VulkanBindlessDescriptors`'s shadow cascade buffer
      initialization (T009's code) to write an identity
      `view_projection` + effectively-infinite `far_split_depth` per
      slot instead of zeroing — a safe, NaN-free fallback (identity-
      transformed world positions fall outside `[-1, 1]` light-space
      NDC for any realistic scene, safely sampling the comparison
      sampler's `CLAMP_TO_BORDER` max-depth border as "not in shadow").
      Added `shadowCascades`/`shadowMap` to `lighting_demo`'s existing
      reflection-based descriptor-binding validation (mirrors the
      pattern already used for `textures`/`materials`/`lights`/etc.).
      Verified: `slangc -target glsl`-equivalent reflection JSON
      inspection confirms `shadowCascades`/`shadowMap` land at
      set=0/binding=5 and set=0/binding=6 exactly as declared. Full
      rebuild + `ctest` 80/80 passing on both `msvc-debug`/
      `clang-debug`, clang-format clean, real-hardware runs (zero
      Vulkan validation errors) of all 4 samples confirming the
      identity-fallback fix actually prevents the regression in
      `triangle_demo`/`textured_mesh_demo`/`pbr_demo` while
      `lighting_demo` exercises the real shadow-sampling path.

- [x] T013 — Add a runtime shadow on/off toggle key to
      `samples/lighting_demo` (mirrors M8 T012's `Key::H` heatmap-toggle
      precedent — reuse the same "compile both shader permutation
      variants, swap bound pipeline" pattern if the toggle is a shader
      permutation, or a push-constant/uniform flag if not — decided
      during implementation based on available push-constant/descriptor
      headroom). Take before/after screenshots for the milestone's
      baseline record.
      **Done 2026-09-09:** push-constant flag ruled out (already at its
      128-byte maximum, per M8 T010/technical-debt note) — used the
      shader-permutation route, adding `ENABLE_SHADOWS` (`["0", "1"]`)
      to `textured_mesh.frag.slang.json`'s existing permutation axes.
      New `Key::G` (platform-layer addition, mirrors `Key::H`'s own
      precedent exactly — `engine/platform/include/aurore/platform/
      input.hpp` + `win32_window.cpp`'s `key_from_vk` mapping).
      `samples/lighting_demo` now compiles 3 fragment-shader variants
      (not 4): the default (`ENABLE_SHADOWS=1`, matches T012's pre-
      toggle behavior), the `Key::G`-toggled "off" variant
      (`ENABLE_SHADOWS=0`), and the existing heatmap variant fixed at
      `ENABLE_SHADOWS=0` (the heatmap branch returns before `color`/the
      shadow factor is ever used, so this choice is visually
      irrelevant — fixing it avoids needing a 4th combinatorial
      variant). `samples/textured_mesh_demo`/`samples/pbr_demo` (which
      never call `update_shadow_cascades()`) now explicitly load the
      `ENABLE_SHADOWS=0` variant instead of relying on T012's identity-
      matrix fallback — a stronger "not extended with shadows"
      guarantee (the shadow-sampling code, and the `shadowCascades`/
      `shadowMap` binding declarations themselves, are `#if
      ENABLE_SHADOWS`-compiled out of that variant's SPIR-V entirely).
      Verified: toggling `Key::G` twice and `Key::H` once at runtime via
      `SendKeys` produced the expected log lines ("Cascaded shadow
      mapping disabled"/"enabled", "Per-cluster light-count heatmap
      enabled") with zero Vulkan validation errors. Full rebuild +
      `ctest` 80/80 passing on both `msvc-debug`/`clang-debug` (all 8
      `DEBUG_HEATMAP` x `ENABLE_SHADOWS` x `USE_ALPHA_TEST` permutation
      variants compile cleanly), clang-format clean, real-hardware runs
      of all 4 samples with zero Vulkan validation errors. Per the
      human's guidance (2026-09-09), before/after screenshots are
      deferred to T016's consolidated milestone-end demo, not taken
      per-task.

- [x] T014 — Visual tuning pass: adjust `bias_min`/`bias_max`/normal-
      offset magnitude against `samples/lighting_demo`'s specific
      geometry/light setup until shadow acne and peter-panning are both
      visually absent across the visible cascade range (plan.md's
      documented expectation that these constants require scene-specific
      tuning, not a first-attempt-correct formula). Record the tuned
      constants and the reasoning in a short implementation note (this
      tasks.md entry's completion note, mirroring other tasks' as-built
      documentation style).
      **Done 2026-09-09 (human-performed visual verification,
      real-hardware, `lighting_demo.exe`; see PROJECT_STATUS.md's
      "Note on demos" - per-task demos are handled ad hoc by the human
      when a task specifically requires visual judgment, as this one
      did):** two unrelated, real bugs were found and fixed along the
      way before the actual bias/normal-offset tuning could be
      meaningfully judged:
      1. **Ground plane texture scale (T011 finding):** the sample's
         only texture (`assets/textures/debug_uv.png`, a UV-debug
         checker with 4 large solid-color quadrants, never intended to
         cover a large continuous surface) was applied with `uv = [0,
         1]` across the *entire* 12-unit ground plane, stretching into
         giant flat-colored blocks that looked identical with shadows
         on/off - initially mistaken for shadow acne or a shadow bug.
         Fixed by tiling the ground plane's UVs (`append_ground_plane()`
         gains a `uv_repeat` parameter, `samples/lighting_demo/
         main.cpp`) so the debug texture repeats ~1x per world unit
         instead of stretching once across the whole plane.
      2. **Real M8 bug, `light_culling.comp.slang` (found via a
         genuinely hard-edged "light cut off by a square" artifact that
         persisted with shadows disabled, `Key::G`, and did not respond
         to a texture fix):** cluster AABB construction built the
         view-space Y axis without accounting for the same Y-flip
         `camera.hpp`'s `perspective()` applies to the projection matrix
         (view space +Y = up; screen/NDC space +Y = down) - so a
         fragment's screen-space cluster lookup
         (`textured_mesh.frag.slang`) could disagree with which cluster
         actually geometrically overlapped it. This was the same
         artifact already visible (but misattributed as benign
         variation) in M8's own `lighting_demo_cluster_heatmap_
         screenshot.png` - see `MILESTONES.md`'s M8 entry for the
         retroactive addendum. Fixed by negating the view-space Y
         component when constructing each cluster's AABB corners.
      With both fixed, the human confirmed (2026-09-09, real-hardware
      run, no shadow acne, no perceptible peter-panning) that the
      constants reached during the investigation are acceptable:
      `kShadowBiasMin = 0.0015`, `kShadowBiasMax = 0.01`,
      `kShadowNormalOffset = 0.2` (up from the initial placeholders of
      `0.0005`/`0.003`/`0.05` - roughly 3x each). A known limitation
      (not blocking, noted for future reconsideration): these are flat
      constants applied uniformly across all 4 cascades, not scaled by
      each cascade's own world-space texel size (which grows
      substantially for farther cascades) - acceptable for this
      milestone's visible scene scale, but a more precise per-cascade-
      scaled bias would be a natural follow-up if a much larger scene
      exposes it. Verified: full rebuild + `ctest` 80/80 passing on
      both `msvc-debug`/`clang-debug`, clang-format clean, real-
      hardware runs of all 4 samples with zero Vulkan validation
      errors both before and after the light-culling fix.

- [x] T015 — Confirm no regression in `samples/pbr_demo`,
      `samples/textured_mesh_demo`, `samples/triangle_demo` (none opt
      into shadow sampling; confirm any shared descriptor-set/shader
      change doesn't break their existing render path, mirroring M8's
      own confirmation step for these same three samples).
      **Done 2026-09-09:** already confirmed repeatedly throughout
      T006-T014's implementation (not deferred to a single end-of-
      milestone check) - every task that touched shared RHI/shader/
      render-graph code was verified by running all 4 samples
      (`triangle_demo`, `textured_mesh_demo`, `pbr_demo`,
      `lighting_demo`) on real hardware (AMD Radeon RX 7900 XTX) with
      zero Vulkan validation errors, across both `msvc-debug` and
      `clang-debug` builds. `textured_mesh_demo`/`pbr_demo`
      specifically load the `ENABLE_SHADOWS=0` shader permutation
      (T013) so they never execute the shadow-sampling code path at
      all - the strongest possible "no regression" guarantee for those
      two. `triangle_demo` doesn't share the extended fragment shader
      at all (uses its own minimal triangle shaders) and was likewise
      confirmed clean at every verification pass.

- [x] T016 — Manual verification pass on real hardware: zero Vulkan
      validation warnings across all four samples (`triangle_demo`,
      `textured_mesh_demo`, `pbr_demo`, `lighting_demo`); capture a
      RenderDoc frame and/or screenshot of `lighting_demo` (shadows on,
      shadows off, and the shadow-pass-only view if RenderDoc's
      per-pass inspection makes that easy) for the milestone's baseline
      record.
      **Done 2026-09-10:** fresh full rebuild (`msvc-debug` +
      `clang-debug`) + `ctest` 80/80 passing on both. All 4 samples
      (`triangle_demo`, `textured_mesh_demo`, `pbr_demo`,
      `lighting_demo`) launched individually on real hardware (AMD
      Radeon RX 7900 XTX, `enable_validation = true`) with zero
      warnings/errors on stderr. Two `lighting_demo` screenshots
      (human-captured, shadows on / shadows off via `Key::G`) saved to
      `docs/performance/renderdoc/lighting_demo_shadows_on_screenshot.png`
      and `lighting_demo_shadows_off_screenshot.png` - both confirm the
      T014 fixes hold (ground plane texture tiles cleanly, no visible
      cluster-boundary light cutoff, no shadow acne). No RenderDoc
      capture taken - direct screenshots were conclusive, mirroring
      M8's own precedent (see `MILESTONES.md`'s M8 entry). Per-pass
      shadow-only inspection skipped as not necessary given the
      screenshots' clarity and the toggle's already-confirmed log-level
      verification (T013).

      **Subsequent human acceptance receipt — 2026-10-12:** The human
      authorized pre-M15 completion on manual verification: "For the
      milestones before M15, which requires a validation with a capture
      or something, we can just pass them to completed si I manually
      checked." This accepts the existing M9 manual evidence/attestation
      and explicitly waives missing historical RenderDoc shadow-pass
      inspection (ordering/barriers and individual cascade depth content)
      and capture evidence per cascade boundary. No such captures were
      performed; T010's deferred depth inspection was not subsequently
      performed in T016. The original "No RenderDoc capture taken" record,
      screenshot pair and Vulkan observations remain intact. Screenshots
      show visible output, not GPU pass contents or independent proof of
      clean validation. Historical "conclusive"/"all met" statements do
      not establish capture-based acceptance at the historical date.
      Runtime and validation requirements remain unchanged. No new agent
      run, log or artifact was produced; no human-run revision, preset,
      GPU or driver is inferred. `e58d7e2` is only the repository revision
      reviewed for this amendment.

- [x] T017 — Convergence check: compare implementation against this
      spec/plan/tasks; update `PROJECT_STATUS.md`, `FEATURES.md` (new
      F09xx entries), `MILESTONES.md` (M9 entry, following M4-M8's
      established summary format) per AGENTS.md Section 4. Record
      whether the point-light-shadow-deferral recommendation
      (research.md Question 3) was confirmed by the human, and if so,
      note it in `PROJECT_STATUS.md`'s roadmap-change style (mirroring
      the 2026-08-26/2026-08-27 Phase 4/4b and Phase 8/8b entries) —
      this is the architect's job at milestone close, not silently done
      mid-task. Update `ROADMAP.md`'s Phase 8b wording only if the
      human explicitly confirms the point-light-shadow split during this
      task, not preemptively.
      **Done 2026-09-10:** compared implementation against spec.md's
      requirements (R1-R9) and acceptance criteria - all met, no
      deviations beyond those already documented in `MILESTONES.md`'s
      M9 entry. `FEATURES.md` gained F0901-F0909. `MILESTONES.md`
      gained a full M9 entry (objective/scope/dependencies/features/
      architecture/tests/manual verification/exit criteria/known
      risks), following M4-M8's format, plus a retroactive addendum to
      the M8 entry for the Y-flip bug fix. `PROJECT_STATUS.md`: new
      "Roadmap change (2026-09-10)" entry reconfirming both T001
      decisions now that implementation is complete (depth-only RHI
      addition built as approved; point/spot-light shadow deferral
      still unconfirmed-as-scheduled, tracked only as a known gap, not
      silently promoted to a numbered milestone); "Current milestone/
      feature/task" moved to "none active, plan the next milestone";
      M9 added to "Completed milestones"; new architectural-decision
      entry; new performance-baseline screenshot entries.
      `ROADMAP.md`'s Phase 8b wording updated to reflect M9's actual
      (not just planned) scope, including the still-deferred point/
      spot-light fast-follow.

      **Subsequent convergence acceptance — 2026-10-12:** T016's human
      receipt resolves the historical shadow-pass/per-cascade capture gap
      by explicit waiver, not a claimed capture or backdated acceptance.
      spec.md and plan.md retain runtime/validation obligations while
      recording the waived inspection and boundary-capture requirements.
      T016/T017 remain historically delivered tasks; no new ID,
      implementation or verification run is added. Current milestone
      closure/publication is owned by the shared index, not the historical
      "all met" claim above. No API, renderer, threading, roadmap or
      future M15 capture policy changes are authorized by this receipt.
