# ADR-0017: Full-handle viewport IDs and synchronous pixel picking

Status: ACCEPTED (2026-10-13) — human architecture decision. Individual implementation/acceptance/publication state is owned by the 0018 task ledger; bounded RHI capability T003 is distinct from the actual editor picking/input/layout tasks.
Owning task: [0018:T001](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks), sole draft [PR #87](https://github.com/etherhum/aurore-engine-archive/pull/87).
Approval evidence: [0018:T001 approval receipt](../../.specify/specs/0018-editor-viewport-selection/tasks.md#t001-architecture-approval-receipt-2026-10-13): exact selected options **Approve GPU synchronous packet** and **Approve submitted-frame contract** after reviewing this packet in draft PR#87 at `707f264`. Product approval alone did not supply it.
Source baseline: `3837a2a31165cf9cbb8fae352916c04ef28433ac`; [research](../../.specify/specs/0018-editor-viewport-selection/research.md) owns source facts, official references and unmeasured alternatives.
Amends: ADR-0003/0006/0010 only at the bounded capabilities/ownership/frame/input/selection clauses below; existing ECS/scene/asset formats and ownership remain unchanged. No engine implementation or runtime acceptance is claimed by this decision task.

## Context

The editor draws procedural and imported opaque indexed meshes from GPU-only MeshAsset handles, using world transforms, a single-sample RGBA8/D32 viewport and strict LESS depth. The same frame renders viewport pixels before ImGui samples them. Selection currently belongs to Hierarchy; equal numeric Entity handles can occur in a replacement Scene.

## Problem

Select the actual visible mesh surface without colliders, CPU geometry special cases, stale entity/scene selection or a second selection authority. Resolve pixel/depth fidelity, resource/synchronization/API ownership, input-associated frame policy and the click latency tradeoff before code.

## Options

| Option | Fidelity and ownership | Tradeoff |
|---|---|---|
| CPU retained triangles | Extend MeshAsset/importer and all four procedural registration callers with owning positions/full indices; frame-snapshot triangle query. | No GPU readback; retained memory and triangle work. Ordinary rays do not exactly match Vulkan silhouette/shared-edge/depth precision. A CPU raster evaluator still needs an explicitly accepted precision contract. |
| Same-pass RG32 full-handle IDs, synchronous readback | Selected. Existing draw writes color and `{index,generation}` with the same depth/coverage; separate editor scene epoch. | One extra 8-byte-per-texel attachment every viewport frame; an admitted click blocks on a private completion fence. No CPU geometry or per-frame ID table. |
| Same-pass R32 ordinal IDs | Same coverage, four-byte-per-texel attachment plus immutable frame-specific ordinal-to-full-Entity table. | Less image payload, but per-frame mapping work/storage/lifetime. Index-only plus current generation is unsafe. |
| Same-pass IDs, asynchronous readback | Same coverage if the old ID texel is copied before overwrite and its snapshot is retained. | Requires durable submission/completion identities, reusable readback slots and deferred admission. Current reused frame fences are not that public contract. |

Independent ID replay is not preferred: duplicate geometry work and additional snapshots; EQUAL against existing depth does not preserve the original first LESS winner on coplanar ties. A broadened editor-native Vulkan bridge or generic copy/map/submission framework is not needed for this bounded proposal.

## Decision

**Accepted:** RG32 full-handle MRT plus one on-demand synchronous pixel readback. The human approved every bounded API/resource/synchronization/stall and behavioral clause below through the two exact selections in T001; alternatives were not selected. This invocation delivers the decision, not code.

### Vulkan-free capability and clean cutover

- Add `Format::R32G32_UINT` and both Vulkan format translations.
- Add `GraphicsPipelineDesc::auxiliary_color_attachment_format`; Undefined means absent. Keep the primary format and existing one-color/swapchain/depth-only meanings. This is one optional unsigned auxiliary attachment, not arbitrary MRT lists. Reject an auxiliary color on depth-only pipelines.
- Replace the positional `CommandList::begin_offscreen_rendering` signature with `begin_offscreen_rendering(const OffscreenRenderingDesc&)`, containing primary/depth images, float primary/depth clear, optional auxiliary unsigned image and four uint32 clear words. Migrate its sole consumer and backend declaration/implementation; remove the old signature, no overload/shim.
- Add `Device::read_image_pixel_uint2_sync(ImageHandle,uint32_t x,uint32_t y) -> optional<array<uint32_t,2>>`. It accepts only a live single-layer/mip/sample RG32 image with ColorAttachment|TransferSrc usage, in the declared resting ColorAttachmentWrite state. Called outside render_frame recording, on the existing single editor/render thread. It copies raw words; no Entity, Vk type, mapped pointer or allocation escapes.
- Invalid/unavailable input returns no value, not background. Operational GPU failures retain existing error handling and diagnostics. Check format optimal-tiling color/transfer features, exact image-format usage/extent/sample support and two-color-output limits before use; unsupported hardware is reported explicitly, never a CPU/mock fallback or successful acceptance.
- Backend owns one reusable host-visible transfer-destination allocation, command pool/buffer and private fence, initialized once or lazily once and freed before allocator/device teardown. No per-click allocation churn, per-frame host copy, new thread, dependency, queue, timeline or public map/completion API.
- Add editor-specific Slang vertex/fragment variants with matching MVP/color plus two uint push words. SV_Target0 remains current color; SV_Target1 is full Entity. Preserve scene/physics sample shaders. Keep both blend-state elements identical, blending/logic-op disabled and RGBA write mask; do not require an unenabled independentBlend feature.

### Resource and transition ownership

Viewport owns the new ID image alongside color/depth; same extent/sample and same indexed draw, with no second geometry traversal. Clear unsigned ID to `{0xffffffff,0}`; `{0,0}` is a valid entity, not background. ID needs attachment/transfer-source usage only, no sampled descriptor, sampler or bindless slot.

| Action | Sole owner |
|---|---|
| Normal color attachment-to-ImGui-sampling handoff | Viewport, unchanged |
| Depth first-use and reuse dependencies | Viewport |
| ID Undefined-to-attachment and explicit write-to-write reuse dependency | Viewport |
| ID attachment-to-transfer-source-to-attachment round trip, only during the synchronous read | Backend readback transaction |
| Staging transfer-write-to-host-read barrier, queue submission/private fence wait, noncoherent invalidation and two-word copy | Backend readback transaction |
| Swapchain acquire/present and frame semaphore/fence flow | Device, unchanged |
| Scene/image/frame admission and selection | Editor-local authority |

The readback transaction uses the existing universal queue, copies exactly `(x,y,0)` with `(1,1,1)` extent outside rendering, restores the image state, waits its private fence, invalidates noncoherent memory through VMA's aligned allocation helper, then copies two words. Fence completion alone does not replace visibility/invalidation. Viewport must not duplicate the transaction's transfer transitions. Same image layout alone does not establish write-to-write reuse ordering.

This is the explicitly approved named synchronous-readback exception to ADR-0006, plus one auxiliary attachment within the existing direct viewport pass. It is **not** automatic resource-state inference, a general graph bypass or graph migration. Resize/teardown keep the existing idle wait before descriptor/image destruction and invalidate picking first.

### Input-associated frame and coverage contract

A click targets **the most recently submitted logical viewport+UI frame before that click is processed**, not geometry freshly rendered after the click. Retain its scene epoch, image generation, serial, extent, image rectangle and camera/projection metadata. Read its existing ID texel before the next viewport overwrite. Publish candidate metadata only after existing `Device::render_frame` returns true and the viewport actually rendered; never publish inside the callback.

The existing bool is submitted-frame status: present-out-of-date/suboptimal can occur after submission and still returns true. This contract does **not** prove physical compositor scanout correspondence. If physical presentation correspondence is required instead, reject this policy and design a different presentation/input boundary; a fence is not scanout proof. Minimize/recreation/window-resize and changed image rectangle/extent invalidate admission until a matching new logical frame exists; old metadata is never paired with overwritten pixels.

Coverage is the chosen underlying ID texel's actual raster/depth winner, not an analytic ray or a texture-filter blend. Strict LESS retains the first successful draw at exactly equal compared depth, in actual render order (not a promised stable Entity/hierarchy order). Clipping, no culling, one sample and world/index ranges remain the actual color draw's behavior. No transparency/MSAA/alpha-test/skinning semantics are added.

Use ImGui pointer and image-item rectangle in the same screen-coordinate space. Admit `[min.x,max.x) x [min.y,max.y)` and map with `floor(local/displayed_size * rendered_extent)`, top-left to top-left; no extra Y flip/DPI factor or clamp of outside points. Require finite positive dimensions, current visible item and matching snapshot/rectangle/extent. First/unrendered, hidden/collapsed/minimized, zero-area, moved/recreated or otherwise unavailable images are not background hits. After resizing/docking, one or more unavailable frames may preserve selection.

### Shared selection, lifecycle and input ownership

One editor-local main-owned authority holds full Entity, monotonic scene epoch and intent revision. Pass it to all Hierarchy writers/create/delete and viewport application; Inspector/gizmo consume its Registry-validated Entity. Remove g_selected_entity/selected_entity rather than keep a parallel authority or compatibility getter. No Scene/ECS/asset public data change or scene serialization of this state.

Successful load prepares the new Scene first, then advances epoch and clears selection at the committed swap. Failed load preserves scene/epoch/valid selection. Deleted full handles clear before consumption; slot reuse never substitutes current generation for an old picked index. No unsafe Registry/component/cache observers survive calls or invalidation.

Admit only fresh non-repeating left-down originating on the current visible image item, with default popup/active-widget blocking, no drag/drop or externally owned gesture, no right/middle/wheel camera gesture and no current gizmo hover/use. Record gesture origin and retain ownership through release; entering while held cannot pick. Always feed input to ImGui. WantCaptureMouse is not a blanket veto for an image inside ImGui; item/gesture ownership is required. Capture image facts before gizmo submission and evaluate its current exclusion before applying a pick.

Every admitted explicit Hierarchy/viewport/background intent advances revision, including reselection. Result application requires matching scene/image/frame/request-intent and valid full handle. Genuine background clears all consumers; excluded/unavailable/invalid/stale results do nothing. There are no deferred results in this proposal, so no async queue is introduced merely for ordering tests. Apply the synchronous pick before subsequent panels/current render; current-frame gizmo exclusion is evaluated on the previous target and its visual target converges by the next UI frame, as with existing Hierarchy selection after gizmo submission. Hierarchy/Inspector use the new authority immediately; no persistent mismatch.

## Consequences

MeshAsset/importer/procedural registration, UUID/sidecars, Registry/Entity storage, Scene JSON and physics remain unchanged. Editor-local epochs distinguish scenes without an engine lifetime redesign. Existing direct viewport ownership expands only as explicitly listed; ADR-0003/0006/0010 index this approved boundary, without claiming implementation.

Logical ID image payload is `8*width*height` bytes; the readback payload is 8 bytes. R32 mapping alternative is `4*width*height` plus its full-handle table. These are arithmetic, not measured allocations: actual alignment/metadata and bandwidth differ. CPU retention alternative is `sum(12*vertices+4*complete_indices)` plus capacities/metadata. Synchronous clicks can wait behind prior GPU work; no latency number or responsiveness threshold has been measured/approved. Prefer the smallest public synchronization surface now; revisit with actual measurements rather than asserting stalls are negligible.

## Concrete later task/file handoff

Keep every existing task ID and decompose oversized T003 before code: T003 is bounded RHI auxiliary-attachment/readback capability; T003a is the actual editor full-handle path. T004 depends on T003a; no acceptance criterion disappears. The human selected the GPU packet including this decomposition. The nine ordered tasks retain original T000-T007 provenance; this invocation still ends at T001.

| Slice | Concrete files and observable acceptance |
|---|---|
| T002 shared authority | New editor-local selection header/source; hierarchy_panel.hpp/.cpp, main.cpp, Inspector/gizmo callers as needed; tests target wiring and behavior. Prove delete/reuse, equal handles in two scenes, failed-load preservation, committed replacement, explicit intent/background/unavailable admission. No picker. |
| T003 RHI capability | types.hpp, pipeline.hpp, command_list.hpp, device.hpp; vulkan_pipeline.cpp, vulkan_command_list.hpp/.cpp, vulkan_device.hpp/.cpp, vulkan_resources.hpp/.cpp and private barriers if needed; FakeDevice in tests/test_material_instance.cpp. Actual GPU integer MRT/typed clear/two-word copy/ordering/reuse/resize/teardown smoke with clean validation, existing one-color/depth pipelines unchanged; all applicable quality. No editor click routing. |
| T003a real editor path | viewport_panel.hpp/.cpp, main.cpp pipeline/snapshot, editor-specific shader pair and editor/CMakeLists.txt; appropriate real-path behavior/GPU fixtures. Actual procedural/imported/transformed/overlap/hole/clip/tie hit/miss and full-handle outcomes, read-before-overwrite/scene/image rejection; no mock picker. |
| T004 UI | viewport_panel.hpp/.cpp, main.cpp camera/frame order, gizmo.hpp/.cpp if exclusion result is factored, current panel callers and behavior tests. Half-open/fractional/DPI/offset coordinates, originating gestures/current gizmo/popup exclusion and real GUI shared targets/lifecycle. |
| T005 layout | main.cpp or small editor-local initializer, installed ImGui settings/docking interfaces. Isolated fresh/custom/existing launches, actual settings/log preservation; no dependency/version/settings migration. |

Read source/RHI caller implementations via LSP before exported code changes. Main observed begin_offscreen_rendering's sole external consumer in Viewport and Device implementations VulkanDevice/FakeDevice; no shims. Any material change to this accepted mechanism needs explicit disposition and owning amendments before code, not an as-built note.

Implementation navigation (2026-10-14): T003 changes only the approved RHI/
backend capability plus sole offscreen caller and FakeDevice cutover. Backend
metadata invalidates readback immediately on logical image retirement while
existing deferred physical destruction/getters stay; a callback-scoped guard
rejects reads during frame recording. Private staging/command/fence storage
is reused; state remains a caller precondition, not inferred tracking. The
owning ledger records actual GPU/quality proof, coherence limits and delivery.
No editor ID shader, full mesh picking, clicks or layout is implemented by T003.

Implementation navigation (2026-10-14): T003a adds the editor-specific 88-byte
MVP/color/full-Entity shaders and same-draw owned RG32 ID image. Main publishes
Viewport's value-only candidate after actual render_frame status; current item
rectangle/extent/visibility and scene/image/serial guards admit a synchronous
old-texel read before overwrite. Main's delivered SelectionState owns result
generation/scene/intent validation. Real mesh-path acceptance and measured
resource/host/attachment cost are in the owning task ledger. No image-click
routing, asynchronous queue, asset representation change or new bridge is added.

## Required later measurements and validation

Run the existing full six-preset/analysis/format gates for source tasks and the plan's actual GUI/log matrix. GPU exercise must include live Entity `{0,0}` versus null, procedural and imported geometry without colliders, parent/nonuniform/reflected transforms, nonzero index ranges, front/rear exposed coverage, holes, silhouettes, clip planes and equal-depth ties. Move camera/object between logical frames to prove old-texel read before overwrite. Exercise first/hidden/minimized/resize/dock/DPI frames, deletion/reuse, successful/failed loads, repeated clicks and cleanup. Noncoherent behavior requires an actual suitable memory type/scenario; do not claim it from source inspection.

Record actual host readback and click-to-selection durations, representative mesh/instance counts, attachment-on/off GPU frame cost and actual allocation bytes, GPU/driver/extent/display scale plus full validation logs. No invented pass threshold or estimate-as-result. T006 retains complete cross-task GUI acceptance; T007 retains full convergence.

## Rejected alternatives

Reject collider/AABB-only or primitive-specific selection, CPU/GPU fallback pairs, current-generation reconstruction, separate panel selection, float clear for integer null, depth-EQUAL replay, per-frame host copies, per-click staging churn, duplicate transition owners and raw Vulkan leakage into generic APIs. CPU geometry and async completion remain legitimate different designs requiring their own explicit accepted consequences, not quietly added fallbacks.

## Future reconsideration criteria

Measured click stalls or attachment bandwidth/memory pressure justify revisiting async completion/R32 mapping. CPU geometry becomes relevant if another approved consumer needs it. Alpha testing/transparency/MSAA/skinning/postprocessing, reusable lit renderer or a real graph migration reopen coverage/frame/transition design. Existing reset-before-acquire frame-fence ordering is a separate source-derived risk, not a reproduced bug or permission to fix frame orchestration here; record any observed acceptance failure and seek scoped disposition rather than silently expand this task.

## Amendment (2026-10-16): lit meshes and light markers write the entity-id target

Approved in [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) (0021:T000). The picking contract is unchanged: the same `R32G32_UINT` full-handle auxiliary target, the same same-draw submission-gated metadata and guarded old-texel read, the same image-local click routing and null clear. Only the producer changes: the scene renderer's `ENTITY_ID_OUTPUT` permutation writes the id from the per-instance stream for lit meshes and for the unlit light markers (0021:T002/T004), replacing the flat `editor_viewport` fragment output.

## Amendment (2026-10-16, second): two interactive tabs

The picking contract is unchanged ([ADR-0020 amendment](ADR-0020-editor-lit-scene-rendering.md) of the same date). With a Viewport and a Renderer tab, only the selected tab renders and is picked; its click and id readback use the same `R32G32_UINT` target contract, the same image-local mapping and the same guarded old-texel read, and a hidden tab performs no pick. Selection stays the single shared `SelectionState`.
