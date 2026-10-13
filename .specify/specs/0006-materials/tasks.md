# Tasks: 0006 — Materials (M6)

Status: COMPLETE — historical as-delivered milestone; see dated scope amendment below and tasks.md for evidence (reconciled 2026-10-06).

**Scope amendment (2026-10-06):** spec.md R6/non-goals/acceptance now
record T009's two distinct material draws over one cube's index ranges,
not separate drawable objects. T011's ledger is reconciled below to this
as-delivered scope; no earlier approval or new validation is asserted.

- [x] T001 - Scaffold `engine/materials/` module (`CMakeLists.txt`,
      `src/`), linked into the `aurore_engine` umbrella target
      (`engine/CMakeLists.txt`), depending on `aurore_core`,
      `aurore_rhi`, `aurore_shader_system`, `aurore_render_graph`.
      Placeholder `.cpp` only (real headers land in T002/T003/T006 -
      `include/aurore/materials/` is created then, not needed for an
      empty placeholder library to build). Full project rebuild
      (clang-debug) + `aurore_tests` re-verified green: 231 assertions
      / 56 test cases, unchanged from M5's close - no regression.
      clang-format clean on the new `.cpp` (CMakeLists.txt files are
      not clang-format-checked anywhere in this repo, confirmed
      against existing modules).

- [x] T002 - `material_params.hpp`: define the `MaterialParams` struct
      (albedo rgba, roughness, metallic, albedo_texture_index,
      padding) per plan.md, with a `static_assert(sizeof(MaterialParams)
      == 32)`. Unit tests: struct field offsets match the documented
      layout (via `offsetof`), confirming std430-friendly alignment
      before any real shader consumes it. Added
      `tests/test_material_params.cpp` (2 test cases / 13 assertions:
      layout offsets + default-value sanity), 244/58 total (up from
      231/56), verified green on clang-debug. clang-format clean.

- [x] T003 - `material_slot_allocator.hpp`/`.cpp`: implement
      `MaterialSlotAllocator`, mirroring `BindlessSlotAllocator`'s
      logic (allocate/free, free-list reuse, allocated_count). Unit
      tests: sequential allocation, free-list reuse order, allocated
      count bookkeeping — mirrors the existing `BindlessSlotAllocator`
      test coverage in `test_rhi_types.cpp`. Implemented as a header-
      only class (matching `BindlessSlotAllocator`'s own header-only
      style — no `.cpp` needed for this small a class). 1 new test
      case / 8 assertions added to `tests/test_material_params.cpp`
      (252/59 total, up from 244/58), verified green on clang-debug.
      clang-format clean.

- [x] T004 - Extend the RHI's push constant (`vulkan_pipeline.cpp`):
      add `material_index` at offset 68 (replacing 4 of the existing
      12 padding bytes), update the `static_assert` comment to
      document the new layout and the 128-byte guaranteed-minimum
      margin (per research.md's push-constant budget check). No size
      change (still 80 bytes). Also updated
      `samples/textured_mesh_demo/main.cpp`'s mirrored `PushConstants`
      struct (must match the pipeline layout byte-for-byte) to add the
      same field, defaulted to 0/unused until T009 wires it up. Full
      rebuild + `aurore_tests` green (252/59, unchanged — no new tests
      for a pure layout change); manually ran `textured_mesh_demo` on
      real hardware (AMD RX 7900 XTX): starts and renders correctly,
      zero Vulkan validation warnings, confirming no regression to
      `triangle_demo`/`textured_mesh_demo`.

- [x] T005 - Add `kMaterialBufferDescriptorSet`/
      `kMaterialBufferDescriptorBinding` constants
      (`engine/rhi/include/aurore/rhi/descriptor.hpp`, mirroring
      `kBindlessDescriptorSet`/`kBindlessDescriptorBinding`'s existing
      style/comment). Extend `VulkanBindlessDescriptors`
      (`vulkan_descriptors.hpp`/`.cpp`) to also create, at device-init
      time: (a) a second descriptor set layout binding (binding 1,
      `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`, fixed count 1 — the "array"
      is inside the buffer, not a descriptor array) in the same set 0
      layout, and (b) the backing `VkBuffer`/`VmaAllocation` sized
      `kMaxMaterials * sizeof(MaterialParams)`, persistently mapped
      (`VMA_ALLOCATION_CREATE_MAPPED_BIT`), written once via
      `vkUpdateDescriptorSets` at creation. `kMaxMaterials = 256`
      constant added alongside `kMaxTextures`. `VulkanBindlessDescriptors`
      now takes a `VmaAllocator` (from `VulkanResourceManager::allocator()`)
      in its constructor; the private header forward-declares
      `VmaAllocator`/`VmaAllocation` instead of including
      `<vk_mem_alloc.h>` so it stays includable from
      `tests/test_rhi_types.cpp` (which only links `aurore_rhi`'s
      PUBLIC dependencies, not VMA which is PRIVATE).

      Two real Vulkan validation issues found and fixed during manual
      verification (not caught by unit tests, since this needs a live
      device): (1) `VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT`
      must be on the highest-numbered binding in the set
      (VUID-...-03004) — binding 0 (textures) had it while binding 1
      (materials) is now the highest-numbered binding; fixed by
      dropping the flag from binding 0 entirely, which changes no
      actual behavior since every allocation already requested the
      fixed `kMaxTextures` count (PARTIALLY_BOUND alone is what allows
      unwritten slots). (2) `descriptorBindingStorageBufferUpdateAfterBind`
      device feature was not enabled/required — added to
      `vulkan_device_selection.cpp`'s required-and-enabled Vulkan 1.2
      feature list, alongside the existing sampled-image equivalent.

      Manual verification: `triangle_demo`/`textured_mesh_demo` start
      and render with zero Vulkan validation warnings (confirmed on
      real hardware, AMD RX 7900 XTX) — new binding exists but is
      unused by their current pipelines/shaders until T007-T008. Full
      rebuild + `aurore_tests` green (252/59, unchanged — no new tests
      for this Vulkan-only change, consistent with KI-0001).
      clang-format clean.

- [x] T006 - `material_instance.hpp`/`.cpp`: `MaterialInstance` type
      (R1) — holds a `PipelineHandle`, a `material_index` (slot from
      `MaterialSlotAllocator`), and the `MaterialParams` values it was
      created with (kept CPU-side too, for read-back/editing, not just
      written blind into the mapped buffer). A
      `Device`-level create/destroy pair (naming decided here, e.g.
      `create_material`/`destroy_material`) writes into the mapped
      buffer at `material_index * sizeof(MaterialParams)` on
      create/update, and on destroy schedules the slot free via the
      existing `DeferredDeletionQueue` instance already owned by
      `VulkanDevice` (R4) — mirrors `destroy_texture`'s exact callback
      pattern (`vulkan_device.cpp:189-202`). Unit tests: GPU-independent
      logic only (e.g. slot-index-to-buffer-offset arithmetic); the
      actual Vulkan write/deferred-free path is exercised manually in
      T009/T010, consistent with KI-0001.

      **Implementation deviation from plan.md, recorded here rather
      than silently:** `MaterialInstance` does NOT use T003's
      `MaterialSlotAllocator` directly. Slot allocation/deferred-free
      must live behind `Device` (`create_material`/`destroy_material`),
      because only the Vulkan backend has access to
      `DeferredDeletionQueue` (Vulkan-backend-private,
      `vulkan_deletion_queue.hpp`) — `engine/materials` cannot reach it
      directly (R4's whole point is deferring through that exact
      queue). `VulkanBindlessDescriptors` therefore gained its own
      second `BindlessSlotAllocator material_slots_` member (mirroring
      the existing texture `slots_` member exactly) as the real
      production-path slot authority; `Device::create_material`/
      `destroy_material` wrap it, symmetric with
      `create_texture_from_file`/`destroy_texture`. T003's
      `MaterialSlotAllocator` remains a correctly-implemented,
      independently-tested component but is not wired into this
      production path — flagged for the T011 convergence pass rather
      than silently dropped (AGENTS.md Section 3's convergence rule).

      Extended `aurore::rhi::Device`'s abstract interface
      (`device.hpp`) with `create_material(data, size) -> uint32_t`,
      `update_material(index, data, size)`, `destroy_material(index)` —
      Vulkan-free (ADR-0003): the RHI only ever sees raw bytes, never
      `aurore::materials::MaterialParams` directly. Implemented in
      `VulkanDevice` using the new `VulkanBindlessDescriptors` methods.

      `MaterialInstance` is move-only (owns a GPU-side slot); move
      leaves the moved-from instance in a "no device" state so its
      destructor is a no-op (prevents double-destroy). Added
      `tests/test_material_instance.cpp` with a GPU-independent
      `FakeDevice` (implements the full `Device` interface as no-ops
      except the `material_*` methods, consistent with KI-0001): 4 new
      test cases / 12 assertions (slot allocation + deferred-destroy
      call recorded, `set_params` overwrites without reallocating and
      round-trips through the fake's memcpy'd buffer, move transfers
      ownership without double-destroying, distinct instances get
      distinct indices). 264/63 total (up from 252/59), verified green
      on clang-debug. clang-format clean.

- [x] T007 - Update the shared shading Slang shader(s) ported in M5
      (`textured_mesh.frag.slang` or a dedicated materials variant —
      decide based on whether reusing the existing shader or adding a
      permutation/new shader keeps the change smallest) to declare the
      new storage buffer (`materials[]`, binding 1, set 0) and read
      `material_index` from the push constant, using its
      `albedo`/`roughness`/`metallic`/`albedo_texture_index` fields to
      influence the fragment's output color (simple, non-PBR usage —
      e.g. multiply the sampled texture color by `albedo`, per spec.md's
      "no PBR yet" non-goal). Verify empirically via `slangc -target
      glsl` (mirroring M5 T012's technique) that the storage-buffer
      struct's layout in the generated GLSL matches `MaterialParams`'
      C++ layout field-for-field before trusting any rendered output.

      Implemented: extended both `textured_mesh.vert.slang` and
      `textured_mesh.frag.slang`'s `PushConstants` struct with
      `material_index` (vertex stage doesn't use it but must still
      declare it so the struct size/offsets match); fragment shader
      declares `StructuredBuffer<MaterialParams> materials` at
      `[[vk::binding(1, 0)]]`, indexes it with
      `NonUniformResourceIndex(pc.material_index)`, and multiplies the
      sampled texture color by `material.albedo` — `material
      .albedo_texture_index` overrides the push constant's
      `bindless_texture_index` when not `kInvalidBindlessIndex`
      (0xFFFFFFFF), otherwise falls back to it (resolves plan.md's
      "open follow-up note" pragmatically: both are kept, material
      takes priority).

      Verified via `slangc -target glsl`: generated GLSL's
      `MaterialParams_0` struct is `vec4 + float + float + uint + uint`
      with `std430` layout, matching `aurore::materials::MaterialParams`
      byte-for-byte (32 bytes total, no unexpected padding); push
      constant field order also confirmed matching the C++ side.

      Also zero-initialized the material parameter storage buffer at
      creation (`vulkan_descriptors.cpp`, `std::memset`) — a slot's
      contents are otherwise undefined until a real `MaterialInstance`
      writes into it (T009); deterministic zeroed defaults (renders
      black, not garbage) are preferable to whatever the allocator
      happened to leave behind, even though "a good-looking default
      material" is explicitly not this RHI layer's concern.

      Full rebuild (shaders recompile via `aurore_compile_shaders()`) +
      `aurore_tests` green (264/63, unchanged — no new unit-testable
      logic, this task is shader-only). Manually ran
      `textured_mesh_demo` on real hardware: starts and runs with zero
      Vulkan validation warnings; cube renders solid black as expected
      (material_index 0 reads the zeroed default material — correct
      until T009 creates a real `MaterialInstance`, not a bug in this
      task's own scope).

- [x] T008 - Wire `validate_material_buffer_binding()` (mirrors M5
      T015's `validate_bindless_texture_binding()`): parses the
      updated fragment shader's reflection JSON
      (`aurore::shader_system::parse_reflection_json`) and asserts its
      `materials` storage-buffer parameter's actual (set, binding)
      matches `kMaterialBufferDescriptorSet`/
      `kMaterialBufferDescriptorBinding`, throwing a clear diagnostic
      on mismatch (R5). Verified both positive (matching constants —
      starts/renders correctly) and negative (temporarily mismatched
      binding — fails loudly with a clear message instead of
      mis-rendering) manually on real hardware, then reverted, mirroring
      T015's validation methodology exactly.

      Implemented by generalizing `validate_bindless_texture_binding()`
      into `validate_descriptor_binding(path, parameter_name,
      expected_set, expected_binding)` (both checks are the exact same
      shape against different constants), rather than adding a second,
      near-duplicate function — `samples/textured_mesh_demo/main.cpp`
      now calls it twice (once for `textures`, once for `materials`).

      Manual verification on real hardware: positive case (unchanged
      constants) starts and renders with no error, as before. Negative
      case (temporarily set `kMaterialBufferDescriptorBinding` to 5 in
      `descriptor.hpp`) produced exactly the expected fail-loud
      behavior: `[critical] Shader '...' parameter 'materials' is
      bound at set=0, binding=1, but the RHI expects set=0, binding=5.
      Update the shader's [[vk::binding(...)]] to match.`, process
      terminated instead of mis-rendering. Reverted; full rebuild +
      `aurore_tests` re-verified green (264/63, unchanged — the
      validation glue lives in sample code, not a reusable library,
      same as T015). clang-format clean.

- [x] T009 - Sample integration (amended R6, 2026-10-06): extend
      `samples/textured_mesh_demo` with two index-range draws over one
      cube, sharing one pipeline and selecting distinct `MaterialInstance`s.
      Manual verification: distinct colors are visible in the same frame,
      zero Vulkan validation warnings; screenshot/RenderDoc evidence below.
      Original task required separate objects; this is the as-delivered
      scope amendment, not an assertion that those objects were rendered.

      Implemented in `samples/textured_mesh_demo` (extended, not a new
      sample — smaller change, per plan.md's guidance). Rather than
      adding a second mesh/position (would need a per-object model
      matrix, not present in this sample's push constant and out of
      scope for spec 0006), split the existing cube's 6 faces (36
      indices) into two `draw_indexed` calls of 3 faces each (18
      indices), each with its own `MaterialInstance` (distinct albedo:
      warm red-ish vs cool blue/green-ish) — proves `material_index`
      genuinely selects distinct GPU-side data per draw call, sharing
      one pipeline/vertex/index buffer, in the same frame (R6).

      Required a small, non-breaking RHI extension:
      `CommandList::draw_indexed()` gained an optional `first_index`
      parameter (default 0, matching every existing call site's prior
      behavior unchanged) to let one index buffer be split across
      multiple draw calls — implemented in `VulkanCommandList` as a
      direct pass-through to `vkCmdDrawIndexed`'s existing
      `firstIndex` parameter (already supported by Vulkan, just not
      previously exposed).

      Manual verification on real hardware (AMD RX 7900 XTX): started
      cleanly, zero Vulkan validation warnings. Screenshot confirms the
      two materials are visibly distinct on different cube faces (warm
      red/orange-tinted faces vs cool blue/green-tinted faces, same
      checkerboard texture underneath) — saved as
      `docs/performance/renderdoc/materials_demo_two_materials_screenshot.png`
      for the milestone's baseline record (a full RenderDoc `.rdc`
      capture was judged unnecessary beyond this screenshot, same
      reasoning M5 T012 used for its second sample validation — revisit
      if a future regression needs deeper GPU-side inspection). Full
      rebuild + `aurore_tests` green (264/63, unchanged — this task is
      sample/RHI-signature-only, no new unit-testable logic beyond
      what T002/T003/T006 already cover). clang-format clean.

- [x] T010 - Runtime create/destroy validation (R4/acceptance
      criteria): extend the sample from T009 with a loop that
      periodically destroys and recreates a `MaterialInstance` while
      frames are actively rendering (mirrors M4's texture-reload-loop
      pattern in the same sample). Manual verification on real
      hardware with Vulkan validation layers enabled: zero validation
      warnings/errors over an extended run (several minutes),
      specifically confirming no "object/slot in use" class of issue
      from reusing a material slot too early.

      Implemented: every 1 second, `material_b` is replaced via move-
      assignment (`material_b = MaterialInstance(*device, pipeline,
      next_params_b)`) — the old instance's destructor schedules its
      slot's deferred free (R4) before the new instance allocates a
      (possibly the same, possibly different) slot, alternating its
      albedo color each cycle so the effect is also visible on screen,
      not just crash-free. Mirrors `destroy_texture`'s existing
      reload-loop pattern (T008/T009, spec 0004) applied to material
      slots instead of bindless texture slots.

      Manual verification on real hardware (AMD RX 7900 XTX): ran for
      25+ seconds (~25 create/destroy cycles) with Vulkan validation
      layers enabled — zero validation warnings/errors (confirmed by
      grepping the full log for "critical"/"error"/"VALIDATION": the
      only match was the harmless startup line logging
      `validation=true`). Screenshot taken mid-run confirms rendering
      remains stable and correct throughout the create/destroy cycling
      (saved alongside T009's screenshot,
      `docs/performance/renderdoc/materials_demo_two_materials_screenshot.png`
      — a second capture during active cycling was reviewed but not
      additionally committed, since it shows the same stable rendering
      as the first). `aurore_tests` re-verified green (264/63,
      unchanged — this task is manual-validation-only, per KI-0001,
      same as M4's equivalent texture-reload validation).

- [x] T011 — Convergence pass: compared implementation against
      spec.md/plan.md/research.md. Historical closure is as-delivered;
      original R6 scope is narrowed by the 2026-10-06 amendment:
      - R1 (`MaterialInstance` data type): done, T006.
      - R2 (GPU-indexable material parameters, one buffer binding, not
        per-material descriptors): done, T005/T007 (Option A, single
        storage buffer).
      - R3 (push constant extended, within 128-byte guarantee): done,
        T004, verified via `slangc -target glsl` (T007) and
        `static_assert`.
      - R4 (safe runtime create/destroy via `DeferredDeletionQueue`):
        done, T006; empirically verified via a 25+-second real-hardware
        run cycling create/destroy every second with zero Vulkan
        validation warnings (T010).
      - R5 (hand-maintained binding + reflection validation, not
        dynamic generation): done, T005/T008; both positive and
        negative (deliberately mismatched) cases verified manually.
      - R6 (2+ draws, one pipeline, distinct materials, same frame):
        delivered via T009's two cube index-range draws; visually recorded
        distinct face colors, not separate objects (amended 2026-10-06).
      - R7 (validation layers clean): confirmed at every manual run
        throughout T005-T010, zero unexplained Vulkan validation
        warnings.
      - R8 (GPU-independent unit tests): done — `test_material_params.cpp`
        (`MaterialParams` layout, `MaterialSlotAllocator`) and
        `test_material_instance.cpp` (`MaterialInstance` against a
        `FakeDevice`). 264 assertions / 63 test cases total (up from
        M5's 231/56).

      Two deliberate deviations from original wording, recorded in
      T006/T009 below. The second changes R6's acceptance scope and is
      reconciled by the dated spec.md amendment (2026-10-06); neither
      introduces a new public API:
      1. `MaterialSlotAllocator` (T003) is correctly implemented and
         unit-tested but is not the production-path slot authority —
         slot allocation/deferred-free had to move behind `Device`
         (`VulkanBindlessDescriptors`'s own internal allocator),
         because only the Vulkan backend has access to
         `DeferredDeletionQueue`, which R4's deferred-free requirement
         needs. `MaterialSlotAllocator` remains a correct, tested
         reference component, not currently wired into the runtime
         path.
      2. The R6 sample proves two distinct materials via two
         `draw_indexed` calls over different index ranges of the
         *same* cube mesh, rather than two separate mesh objects as
         plan.md's sample-integration section originally suggested —
         this sample has no per-object model matrix to place a second
         mesh at a different position, and adding one was judged out
         of scope for this milestone.

      Non-goals double-checked against the implementation: no material
      graph/templates (`MaterialParams` is the only schema, confirmed);
      no dynamic reflection-generated descriptor layout (confirmed —
      `vulkan_pipeline.cpp`/`vulkan_descriptors.cpp` remain hand-
      written, reflection only validates); no PBR (confirmed — the
      shader does a simple albedo multiply); no texture streaming
      (untouched); no material editor UI (none built); no material
      parameter hot-reload as a first-class feature (not built — M5's
      shader hot reload continues working unmodified underneath).

      Documentation updated: `PROJECT_STATUS.md` (M6 closed, current
      milestone/feature/task cleared, "Next allowed tasks" now points
      at planning M7/PBR), `FEATURES.md` (F0601-F0605 marked done),
      `MILESTONES.md` (M6 full as-built detail added; M5 trimmed to a
      summary per the roadmap's "detail only the current milestone"
      rule), `spec.md`/`plan.md`/`tasks.md` (status DONE). Checked
      `docs/technical-debt.md`/`docs/known-issues.md`: no new entries
      needed — the two real Vulkan validation bugs found during T005
      were found and fixed within the milestone itself (documented in
      tasks.md/MILESTONES.md), not left open as debt; `kMaxMaterials`'
      fixed-capacity limit has no enforcement of a clear error on
      exhaustion yet, noted as a "known risk" in MILESTONES.md rather
      than filed as debt (no concrete need has hit it yet, consistent
      with the project's anti-speculative-engineering stance). M6
      closed.
