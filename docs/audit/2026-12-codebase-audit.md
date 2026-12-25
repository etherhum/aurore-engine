# Aurore code base audit (2026-12, M38 / 0039:T000)

Status: snapshot of main `d8593ef` (M35 delivered), taken 2026-12-11 on branch `feature/0039-agentic-audit`. The audit is read-only: no source, build or protocol change. Findings describe this revision, so re-verify a cited line before acting on it. Items marked *hypothesis* were not measured.

The program is set by [ADR-0038](../decisions/ADR-0038-agentic-foundation-program.md), and the human's disposition of this report is 0039:T001.

## 1. Summary

Aurore works and is well tested on the CPU side, with 1,244 CTest cases and strict CI. It is also carefully documented. Five structural problems limit where it can go next:

1. **The RHI is not backend-neutral.**
   - `rhi::Device` carries renderer features (lights, cascades, atmosphere, fog, terrain, vegetation).
   - The binding model is Vulkan's descriptor-set layout, published as public constants.
   - Shaders are SPIR-V only.
   - A Metal backend built on today's API would have to re-implement every feature method and mirror 118 hand-written `[[vk::binding]]`/`[[vk::push_constant]]` attributes.
2. **There are two frame pipelines.**
   - The editor uses a hand-sequenced direct path with 41 manual barriers.
   - The render graph cannot express compute, storage or buffers. The fog, vegetation and grass therefore exist only on the direct path.
   - Adding a feature (clouds, particles) costs about five scattered edits, repeated per backend.
3. **Nothing scales by configuration.**
   - Every cost is a `constexpr`: cascades, shadow size, froxel grid, lookup sizes, 1,024 Jolt bodies, 1,024 textures, 256 materials.
   - There is no quality profile, no GPU timing and no GPU memory budget.
   - The job system is unused, and loading, ECS and scene work all run on the main thread.
4. **The editor cannot be driven from outside.**
   - `main()` is a single function of about 1,577 lines, and its state lives in about 40 captured locals.
   - Inspector edits exist only as ImGui side effects.
   - There is no screenshot, log file, `--scene` flag or deterministic clock.
   - Every GPU or UI check needs a person or a live run (KI-0001).
5. **The protocol costs about as much as the work** (*hypothesis*: 30-45% of a code task's tokens).
   - The minimum `/next` start-up is about 35k tokens.
   - The same facts are hand-kept in five places.
   - `main` is always one task behind because of the fold-forward delivery record.
   - About 30% of PRs contain no code.

The program can fix all of these in a dependency-safe order (section 7). The cheapest high-yield steps are the lighter protocol and the agent harness quick wins. Section 8 lists the decisions the human must take.

## 2. Method

Five read-only audits were run, each by a subagent with its own context, over the AGENTS.md 14.6 slices:
- RHI and the Vulkan backend;
- the renderer above the RHI and the shaders;
- core, platform, input, physics, simulation, ECS, scene and assets;
- the editor;
- build, CI, tests and protocol.

Main measured sizes and timings, deduplicated the findings, and re-checked every critical finding against the source at `d8593ef`:
- Jolt `max_bodies = 1024` (`jolt_physics_backend.cpp:30`);
- `aurore_ecs` links `aurore_assets` and `aurore_physics` PUBLIC, and `aurore_assets` links `aurore_rhi` PUBLIC;
- six feature virtuals on `rhi::Device` (`device.hpp:141-278`);
- 118 binding attributes in 34 shader files;
- `int main()` at `editor/main.cpp:135` in a 1,712-line file;
- the render graph's image-only `Usage` enum (`resource.hpp:13-35`);
- `core::JobSystem` with no engine caller.

## 3. Measurements

| Measure | Value |
|---|---|
| Engine C++/Slang lines by module | rhi 9,180; scene_renderer 5,941; assets 5,129; scene 5,042; lighting 2,189; simulation 1,439; platform 1,365; physics 1,159; shader_system 1,113; ecs 967; core 562; render_graph 412; input 247; shadows 213; materials 211 |
| Other trees | editor 18,222 (107 files); tests 47,947 (130 files); shaders 4,773 (52 files); samples 3,858 |
| Largest files | `scene_renderer.cpp` 2,396; `editor/main.cpp` 1,712; `inspector_panel.cpp` 1,535; `edit_history.cpp` 1,277; `vulkan_descriptors.cpp` 1,180; `vulkan_resources.cpp` 1,086; `gltf_mesh_importer.cpp` 1,017 |
| Largest functions | editor `main()` about 1,577 lines (frame lambda about 613); `VulkanBindlessDescriptors` constructor about 680; `SceneRenderer::create_resources` 518; `component_registry()` 292 |
| Comment weight | about 15% of the core/scene/assets lines are comments, about 380 lines cite spec/task/ADR IDs; `descriptor.hpp` is 747 lines, mostly history |
| `/next` start-up | about 35k tokens measured (AGENTS.md says 40-60k): AGENTS.md 7.3k, PROJECT_STATUS 5.0k, next.md 3.1k, constitution 2.5k, MILESTONES index 2.3k, a 0038-sized ledger up to 23.8k |
| Hand-kept rollups | FEATURES 65 KB, MILESTONES 39 KB (longest line 3.8 KB), ROADMAP 23.6 KB; 38 ADRs total 642 KB |
| Per PR | 6.5-17 KB of Markdown across 4-10 files; CI 8.5-9.5 min wall (Tidy 5.0-5.5 min is the critical path), about 15 runner-minutes; docs-only about 1.2 min |
| PRs per milestone | M33 10, M34 13, M35 14; about 30% contain no code |
| Tests | 1,250 `TEST_CASE`s, 1,244 CTest entries in one binary; under 1 min at `-j16`; slowest 8.9 s |
| Disk | `build/` 12 GB with about 300 scratch files at its root; 3 stale `.claude/worktrees` (4.2 GB) that also pollute searches |

## 4. Findings

Severity: **C** critical, **H** high, **M** medium, **L** low. Effort: S (under a day of agent work), M (one milestone task or a few), L (one or more milestones).

### 4.1 RHI and Vulkan backend

| ID | Sev | Finding | Evidence | Recommendation | Effort |
|---|---|---|---|---|---|
| RHI-1 | C | `Device` holds renderer features: lights, cascades, environment, atmosphere, fog, terrain, vegetation, and a device-owned shadow map. Each new feature adds a virtual, a backend buffer, a dirty pair and fake-device updates. | `device.hpp:106-278`; `vulkan_device.hpp:56-76,139-154`; `vulkan_descriptors.hpp:426-469,535-604` | Keep only generic primitives in the RHI (global blocks by slot, bind groups) and move feature state into the renderer. | L |
| RHI-2 | C | The binding model is Vulkan's: a public set-0 "god set" of 19 bindings with UPDATE_AFTER_BIND and PARTIALLY_BOUND, mirrored by hand in the shaders. Slang ignores `vk::binding` for Metal. | `descriptor.hpp:30-233,446-452`; `vulkan_descriptors.cpp:34-221`; `lit_common.slang:184-232` | Bind groups built from Slang `ParameterBlock`s, with binding and size constants generated from reflection. These map onto Metal argument buffers (the M2 is Tier 2). | L |
| RHI-3 | C | Shaders are SPIR-V only: `ShaderModuleDesc::spirv`, the compiler hard-wired to `-target spirv` and launched with `CreateProcessW`, and `.spv` names in callers. | `pipeline.hpp:19-23`; `shader_compiler.cpp:19-31,153-161`; `AuroreShaders.cmake:190-191`; `environment_builder.cpp:182-191` | A `ShaderBlob{format, bytes}` plus a per-backend shader library; compile to both SPIR-V and Metal; launch processes portably. | M |
| RHI-4 | H | The renderer's 128 B push-constant layout is hard-coded in the backend, with one range for all graphics pipelines (KI-0004). | `vulkan_pipeline.cpp:297-345` | `push_constant_size` per `GraphicsPipelineDesc`, as compute already has. | S |
| RHI-5 | H | Synchronization is raw Synchronization2 with no state tracking: 41 manual barriers in the renderer against 1 in the graph. `BufferBarrier` is dead. There are no load/store ops, which costs bandwidth on Apple's tile-based GPUs. | `sync.hpp:13-87`; `command_list.hpp:38-137` | The render graph owns resource state (images and buffers); the backend lowers it to barriers on Vulkan and encoder boundaries on Metal. Add load/store/discard. | L |
| RHI-6 | H | `<vulkan/vulkan.h>` is exported through a public header. The editor uses `ImGui_ImplVulkan`, with `VkDescriptorSet` as the texture id. The Win32 surface is created in two places. | `vulkan_native_handles.hpp:7,28-49`; `editor/main.cpp:249-302`; `asset_preview.cpp:96-125`; `vulkan_swapchain.cpp:106-113` | An ImGui renderer on the RHI (texture id = bindless index); a platform `NativeWindow` (HWND or CAMetalLayer). | M |
| RHI-7 | H | There is no capability or limit query. Multi-draw-indirect support is detected but private, and the alignment is a fixed constant. | `vulkan_device_selection.cpp:215,262`; `descriptor.hpp:454-457` | `Device::capabilities()`, used to gate quality tiers. | S |
| RHI-8 | H | One graphics queue. Every upload, compute job and readback blocks forever on its own pool, staging buffer and fence, and the path is copied three times. Streaming is impossible as built. | `vulkan_resources.cpp:614-709,879-948,994-1045`; `vulkan_compute_job.cpp:356-358` | Merge the three copies, then an upload service: staging ring, timeline semaphore, transfer queue. | M/L |
| RHI-9 | H | An exception inside `render_frame` leaves the fence reset with nothing submitted, so the next frame hangs. Device-lost is not handled (KI-0018). | `vulkan_common.hpp:19-27`; `vulkan_device.cpp:875-922` | A scope guard that submits an empty buffer or re-signals the fence. | S |
| RHI-10 | M | Caps are fixed in the backend (1,024 textures, 256 materials, 64 lights, 16x9x24 cluster grid, 4 cascades, 2,048 shadow map) and copied from other modules by hand. | `vulkan_descriptors.hpp:317-363` | A configuration bounded by the device's capabilities; variable descriptor count. | M |
| RHI-11 | M | No GPU memory budget, no indirect-count draws, no dispatch-indirect, no timestamps, no debug labels, no pipeline cache. | none of these appear in `rhi/vulkan/src` | Budget and timestamps first. | M |
| RHI-12 | M | `CpuToGpu` uploads map, copy and unmap without a flush or bounds check (KI-0018). Callers rely on the private `kMaxFramesInFlight = 2`. | `vulkan_resources.cpp:969-975`; `scene_renderer.hpp:490` | Add a bounds check and a flush; expose `frames_in_flight()`. | S |
| RHI-13 | M | Compute binding uses fixed slots (one of each kind, 32 binds per frame), so a mip chain needs one job per level. | `descriptor.hpp:425-498` | Use the general bind groups (RHI-2). | M |
| RHI-14 | M | Very large functions: the descriptors constructor about 680 lines, `create_graphics_pipeline` about 265, `create_sampled_image` about 240. | `vulkan_descriptors.cpp:16-695`; `vulkan_pipeline.cpp:157-420` | Table-driven layouts; most of this disappears with RHI-1. | M |
| RHI-15 | M | Seven layouts are hand-kept in C++, Slang and stride constants, and one already caused a real bug (KI-0017). | AGENTS.md 14.5; `known-issues.md` KI-0017 | Generate the layouts from Slang reflection, or at least generated `static_assert`s. | M |
| RHI-16 | L | Changing `Device` touches about 7 implementations (`counting_device.hpp` is 1,131 lines). History comments fill the headers, and some are stale (`sync.hpp:80-83`). | `tests/counting_device.hpp` | A shared fake base with no-op defaults; contract-only comments. | S |
| RHI-17 | L | Two `ShaderStage` enums; handles are looked up by id with no generation check. | `compiled_shader.hpp:13-17`; `pipeline.hpp:13-17` | Unify the enums; a slot-and-generation pool. | S |

### 4.2 Renderer above the RHI and shaders

| ID | Sev | Finding | Evidence | Recommendation | Effort |
|---|---|---|---|---|---|
| RND-1 | C | Two frame pipelines. The editor's direct path (`record_prepasses` plus the viewport's manual transitions) has every feature; the render-graph path (lighting_demo) has no vegetation, grass, atmosphere or fog, and the two may not be mixed. The graph is image-only: no compute or storage usages, buffers, transient resources, pass culling or exported states. | `scene_renderer.cpp:2170-2192`; `viewport_panel.cpp:396-435`; `scene_renderer.hpp:305-308`; `resource.hpp:13-35` | One graph-built pipeline for the editor, samples and previews. Extend the graph and have the viewport import the graph's output (this closes KI-0003). | L |
| RND-2 | H | Shaders are loaded by file name and permutation string in the renderer and 7 samples. | `scene_renderer.cpp:290-302,380-408` | A `ShaderLibrary` lookup returning the backend's blob (with RHI-3). | M |
| RND-3 | H | 12 push-constant structs live in `scene_renderer.cpp` and are only size-checked. Constants are copied by hand: the cluster grid in C++ and 3 shaders, `LightData` four times, `ShadowCascadeData` twice. | `scene_renderer.cpp:26-219`; `cluster_config.hpp:19-27`; `fog_common.slang:132-134` | Shared Slang modules as the single source, with C++ generated from reflection (with RHI-15). | M |
| RND-4 | H | No quality system: cascades, shadow resolution, froxel tile and slice counts, lookup sizes, environment cube, terrain LOD and grass density are compile-time or per scene. *Hypothesis:* fog at 4K needs about 400 MB of volumes. | `cascade_data.hpp:12-13`; `fog.hpp:30-31`; `atmosphere.hpp:27-58`; `grass_logic.hpp:98` | A `RenderSettings`/`QualityProfile` passed to the renderer, with today's values as the High profile. | M |
| RND-5 | H | Meshes have no frustum culling: one draw plus 128 B of push constants per mesh, and all 4 cascades redraw every caster. Only vegetation and grass are GPU-culled. | `scene_renderer.cpp:2365-2392,1607-1631` | CPU frustum and per-cascade culling now; GPU instance culling with multi-draw-indirect and Hi-Z later. | S then L |
| RND-6 | H | No GPU timestamps or debug labels, so frame budgets cannot be measured. This was already a gap in M35 (0038:T005a). | none found in the RHI or renderer | Timestamp scopes per pass and a timing overlay in the editor. | S/M |
| RND-7 | M | `scene_renderer.cpp` is a 2,396-line god class with about 70 members. | `scene_renderer.hpp:370-550`; `scene_renderer.cpp:329-847` | Feature modules (shadow, sky, fog, terrain, vegetation, grass, post), each with `prepare()` and `add_passes(graph)`, holding their resources with RAII. | M/L |
| RND-8 | M | The sky environment is rebuilt with blocking compute in `begin_frame` whenever the sun moves, so an animated time of day would stutter. | `scene_renderer.hpp:180-181,237-243` | Time-sliced, double-buffered rebuild. | M |
| RND-9 | M | No render scale, temporal AA or upscaler hook. | `scene_renderer.hpp:319-323` | Separate render and output resolution; an upscaler pass later (FSR, MetalFX). | M/L |
| RND-10 | M | Legacy samples keep a non-instanced shader path alive (7 `#if` branches), and three samples carry their own shaders. | `textured_mesh.frag.slang:94-213`; `pbr_demo/main.cpp:262-265` | Retire them or port them to the scene renderer. | S/M |
| RND-11 | M | No image comparison exists, device creation assumes a window, and readback is one texel. | `test_scene_renderer_frame.cpp:25-70`; `device.hpp:20-25` | Headless device, full-image readback and a golden-image suite (section 6). | M |
| RND-12 | L | The graph silently falls back to declaration order when it finds a cycle; the clear colour is duplicated. | `render_graph.cpp:129-141` | Assert on cycles; share the constants. | S |

### 4.3 Core, platform, physics, ECS, scene and assets

| ID | Sev | Finding | Evidence | Recommendation | Effort |
|---|---|---|---|---|---|
| CORE-1 | C | The layering is inverted. `ecs` links `assets` and `physics` PUBLIC, and `assets` links `rhi` and `materials` PUBLIC, so every ECS user depends on the renderer. `components.hpp` (29 includers) includes the whole physics backend interface for three small types. | `ecs/CMakeLists.txt:11-16`; `assets/CMakeLists.txt:43-48`; `components.hpp:3,6` | Move `AssetId` to core and split `physics/types.hpp` out, so `ecs` links only `core`. | M |
| CORE-2 | C | Jolt has `max_bodies = 1024`, and every tree trunk is one static body, so a forest of more than about 1,000 trees cannot enter Play. `run_tick` walks every body each tick. | `jolt_physics_backend.cpp:30,491-502`; `physics_sync.cpp:240-261` | Configurable capacity; static compound bodies per terrain tile; a separate kinematic list. | M |
| CORE-3 | H | `core::JobSystem` (one mutex queue, no parallel-for, no dependencies) has no engine caller. Jolt runs its own pool of at most 2 workers; everything else is on the main thread. `FrameAllocator`/`TrackedAllocator` are used by tests only. | `job_system.hpp:13-44`; `jolt_physics_backend.cpp:286-301` | A job-system ADR (work-stealing task graph: in-house, or a dependency such as enkiTS or Taskflow), with Jolt on the same pool; adopt or delete the allocators. | L |
| CORE-4 | H | `AssetManager` is a god class: catalog, file authoring, decode, GPU upload, material editing, saving and preview budgets, all synchronous with no unload. The glTF importer uploads to the RHI itself. | `asset_manager.hpp:168-448`; `gltf_mesh_importer.cpp:951-986` | Split into an asset database, CPU importers (no RHI) and a render-side residency manager (async, ref-counted, budgeted per profile). | L |
| CORE-5 | H | ECS lookups hash a `type_index` on every `has`/`get` and per component per entity in `View`; the `View` constructor allocates; `pool_for` inserts on read. | `registry.hpp:97-155`; `view.hpp` | Dense type ids, cached pool pointers, a const view, add/remove hooks. Keep sparse sets until measured. | M |
| CORE-6 | H | Large worlds are not supported: `float` positions, no origin rebasing, one heightfield of at most 2,049 samples, one monolithic scene JSON with file-local ids. | `math.hpp:23`; `scene/terrain.hpp:31`; `scene.cpp:74-99` | A world-partition ADR: cells, chunked scenes, stable GUIDs, a double-precision origin, terrain tiles. | L |
| CORE-7 | H | The platform layer is Win32-shaped: `RawMessageHook` exposes HWND/WPARAM, `Key` has 16 demo keys, and CMake links Win32 libraries and GameInput unconditionally. | `platform/window.hpp`; `input.hpp:11-31`; `platform/CMakeLists.txt:4,6-27` | A neutral event stream with a full key table, per-OS sources, and a platform-backend ADR (SDL3 or Cocoa). | M |
| CORE-8 | M | Two fixed-step accumulators (the Jolt backend's and `TickClock`); `to_wide` copied 3 times and `finite` 4 times. | `jolt_physics_backend.cpp:26-29,469-485`; `tick_clock.cpp:10-23` | `TickClock` only; shared helpers in core. | S |
| CORE-9 | M | Error handling mixes exceptions, `std::expected` and result structs. Only one writer is atomic: scene, sidecar, `.r16`, `.splat` and `.veg` saves overwrite in place, so a crash can leave them out of sync. | `asset_metadata.cpp:25-42`; `scene.cpp:171`; `terrain.cpp:111`; `vegetation.cpp:266` | An error-policy ADR (`expected` at module boundaries) and one `core::fs::write_atomic` used everywhere. | S/M |
| CORE-10 | M | Large functions: `component_registry()` 292 lines, `Scene::load` 186; `Scene::save` resolves parents in O(N²). | `component_serialization.cpp:471`; `scene.cpp:74,96,179` | Split by component; a map for parents. | M |
| CORE-11 | M | Logging builds a string, looks up the registry under a lock and copies a `shared_ptr` on every call. The level is fixed at trace, there is no file sink, and `spdlog.h` is in a public header. | `core/src/logging.cpp`; `core/logging.hpp` | Cached loggers, configurable level, file sink, compile-time stripping. | S |
| CORE-12 | M | `ecs` holds domain types (terrain, vegetation, light, camera). `scene` mixes serialization, noise generation, scattering and eligibility rules. `ecs.cpp` and `scene_module.cpp` are empty. | `ecs/include/aurore/ecs/*.hpp`; `scene/CMakeLists.txt:3-25` | The target layering in section 5. | M |
| CORE-13 | M | Not extensible: fixed `ActionState`, world settings hard-coded as `Scene` fields, a hand-written component registry, no reflection, scheduler, events or plugins. | `input/actions.hpp`; `scene/scene.hpp`; `component_serialization.hpp:156-175` | Field-table reflection driving serialization, the inspector and the automation API; data-driven actions; a system scheduler. | L |
| CORE-14 | L | `path.string()` (lossy on Windows) appears 76 times against 6 `u8string` calls. | `assets/src`, `scene/src` | `core::to_utf8(path)` everywhere. | S |
| CORE-15 | L | Raw native-endian sidecars (`.r16`, `.splat`, `.veg`) and no `JPH_CROSS_PLATFORM_DETERMINISTIC`. | `scene/src/*` | A versioned header; decide determinism when replays across platforms matter. | S |

### 4.4 Editor

| ID | Sev | Finding | Evidence | Recommendation | Effort |
|---|---|---|---|---|---|
| ED-1 | C | `main()` is about 1,577 lines with a frame lambda of about 613, and editor state is about 40 locals captured by about 20 lambdas. Nothing outside `main` can reach the state. AGENTS.md still says 1,067 lines. | `editor/main.cpp:135-1712` | An `EditorContext`/`EditorApp`, with the lambdas as methods. | M |
| ED-2 | C | Inspector edits exist only as ImGui widget side effects, and undo grouping depends on ImGui activation and a global. | `inspector_panel.cpp:51-116,1489-1500` | `set_component(entity, component, json)` reusing the component serialization, with the `record_*` history calls. | M |
| ED-3 | C | Rendering depends on the ImGui layout (panel size, only the visible view renders) and on wall clocks (fog, wind, Play ticks), so images cannot be reproduced. | `main.cpp:423-427,1217-1222,1383-1388`; `play_session.cpp:274` | Explicit render sizes; an injectable clock with a fixed step in scenario mode. | M |
| ED-4 | H | No screenshot: the only readback is one entity-id texel. | `rhi/device.hpp:50-57` | Colour-image readback and a PNG writer. This is a gated RHI change; stb, already a dependency, has a writer. | M |
| ED-5 | H | Entity identity is `index:generation`, which changes on load and undo. | `edit_history.hpp:116-121` | A persistent entity GUID (a gated data-model change), shared with CORE-6. | M/L |
| ED-6 | H | *Hypothesis:* the Hierarchy's Undo/Redo buttons call `history.undo` directly, bypassing `finish_stroke` and the paused-Play terrain collision rebuild. | `hierarchy_panel.cpp:119-128` against `main.cpp:720-735` | Route the buttons through the shared undo action. | S |
| ED-7 | H | Logs go to stdout only, with no file, ring buffer or sequence numbers. | `logging.cpp:31` | `--log-file` and an in-memory ring buffer. | S |
| ED-8 | M | The history's begin/end/cancel code is written out 6 times, and the widget tracker 5 times. `inspector_panel.cpp` is 1,535 lines. | `edit_history.hpp:144-260`; `inspector_panel.cpp:761-1358` | A generic `OpenEdit<T>`; per-component inspector files. Closed by M49 (0051:T008). | M |
| ED-9 | M | At least 6 result types and three status channels. | `main.cpp:585-597,903-907,1490` | One `CommandResult`. | S/M |
| ED-10 | M | A hard-coded demo scene is always built: no `--scene` flag and no New Scene command. | `main.cpp:459-499`; `menu_bar.hpp:21-52` | Add both. | S |
| ED-11 | M | Editor logic files are compiled twice (the executable and the tests); the panels and `main` have no tests. | `tests/CMakeLists.txt:104-182` | An `aurore_editor_core` library; command-level tests. | S |
| ED-12 | L | UX: Escape quits with no prompt (ADR-0018/0026), no scene dirty flag, few shortcuts (no Ctrl+S/O/N, Delete or F2), a world-space-only gizmo with no snapping, unclear "Viewport"/"Renderer" tab names, single selection, the "Scene" window built by 4 `Begin` calls in 3 files. | `gizmo.cpp:23-75`; `dock_layout.cpp:48-56`; `sky_panel.cpp:34,98` | For the UI stage, on top of a command registry with a keymap. Closed by M49 (0051:T004 to T011). | M |

The existing seeds are good. `MenuCommand` and `execute_menu_command` (`menu_bar.hpp:21-137`, CPU-tested) are a small command layer already. The `*_authoring.hpp` files are ImGui-free functions over `(registry, history)`. Component JSON (de)serialization exists (`component_serialization.hpp:22-44`).

### 4.5 Build, CI, tests and protocol

| ID | Sev | Finding | Evidence | Recommendation | Effort |
|---|---|---|---|---|---|
| PROC-1 | H | `main` is always one task behind: delivery facts are folded into the next PR, so every `/next` first verifies the previous PR and edits 4-5 files. | `next.md` section 2; PROJECT_STATUS on main still showed T006 in publication after #255 merged | Derive delivery facts from `gh` when needed; stop storing them by hand. | M |
| PROC-2 | H | The same facts are hand-kept in several files despite constitution section 5: PR numbers appear 15 times in PROJECT_STATUS, 20 in MILESTONES, 29 in FEATURES and 15 in overview, plus 31 full SHAs in PROJECT_STATUS. | the listed files | Generate the checkpoint, index and rollups by script from the ledgers and `gh`. | M |
| PROC-3 | H | Evidence lines reach 3-5 KB against an 800-character rule that nothing enforces. | 0038 `tasks.md`; `task-template.md` | Lint line length in `verify_project_state.ps1`; long evidence goes to the PR body. | S |
| PROC-4 | H | The build is Windows-only: presets use only `cl`/`clang-cl`; vcpkg's `gameinput` and the imgui Win32 binding are unconditional; `windows.h` appears in 9 files; sanitizers fail configure unless the compiler is clang-cl. The constitution names Windows 11 as the only platform. | `CMakePresets.json`; `vcpkg.json`; `CMakeLists.txt:73-75`; constitution section 3 | Platform qualifiers in vcpkg; macOS arm64 presets (Apple clang, Ninja, `arm64-osx`); amend the constitution and ADR-0001. | L |
| PROC-5 | M | Each code PR runs 5 presets plus Tidy plus format, about 15 runner-minutes. Agents also run full Tidy and sanitizers locally, which CI then repeats. | `ci.yml`; runs 48837758819, 48780629785 | Per PR: msvc-debug, Tidy on changed files, format and one sanitizer; the rest nightly or at milestone close. No local full Tidy. | S |
| PROC-6 | M | Delivery takes about 18 steps, and ADR, proof, disposition and convergence work each gets its own PR (about 30% of PRs). | `next.md` sections 5 and 8; PRs #242, #252, #253, #255 | `scripts/deliver.ps1`; fold documentation-only steps into the adjacent code PR; larger light batches. | S |
| PROC-7 | M | One test binary with no labels; affected tests cannot be selected. | `tests/CMakeLists.txt` | CTest labels per module (`ctest -L <slice>`); the editor-core library. | M |
| PROC-8 | M | No GPU in CI: renderer acceptance is a manual live run (KI-0001). | `live-editor-check` skill | Scenario replay with reference images on the self-hosted GPU runner. | L |
| PROC-9 | M | No macOS runner, and the scripts are Windows-only (cmd, vcvars, vswhere, `Win32_VideoController`). | `ci.yml`; `verify_environment.ps1:54-154` | OS branches in the scripts; a self-hosted runner on the M2 Pro, or hosted macOS runners (check private-repo billing). | M |
| PROC-10 | L | The non-MSVC warning flags have never been compiled; `std::print` and `std::expected` must be checked on Apple libc++. | `CMakeLists.txt:47-58` | Expect a first wave of warning fixes. | S |
| PROC-11 | L | Likely flaky tests: the hot-reload watcher and job-system tests (timing and threads). | `test_hot_reload_watcher.cpp`; `test_job_system.cpp` | Timeouts; keep the sanitizers. | S |
| PROC-12 | L | Header and ADR history piles up: ADR-0014 has 8 "Amended:" lines, PROJECT_STATUS gains two dated paragraphs per task, and code headers carry change history. | ADR-0014; `components.hpp:103-129` | Keep current contracts in files and history in Git. | S |
| PROC-13 | L | Disk clutter: 12 GB `build/` with about 300 scratch files at its root (including ledger-editing scripts), 3 stale worktrees (4.2 GB). | `build/`; `git worktree list` | A `build/scratch/` convention; prune the worktrees (they belong to the human or other sessions, so ask first). | S |

## 5. Target architecture (proposal, not approved)

Dependencies point down only. World and systems never see the RHI.

1. **Foundation:** `core` holds math, ids and GUIDs (including `AssetId`), logging, jobs, allocators and fs/utf8 helpers. Third-party code stays private.
2. **Platform:** `platform` interfaces with Win32 and SDL3-or-Cocoa backends. `input` provides data-driven action maps.
3. **Simulation primitives:**
   - `physics` types and interface, with a Jolt backend that reads its capacity from settings;
   - an `ecs` kernel that depends on core only.
4. **World:**
   - `world`: components, hierarchy, world settings as singletons;
   - `procedural`: terrain and vegetation generation;
   - `scene_io`: serialization, migration, chunks.
5. **Asset database:** catalog, metadata and CPU importers, with no RHI.
6. **Systems:** `simulation` with a scheduler and the tick clock. Animation, audio and gameplay join here later.
7. **Rendering:**
   - an `rhi` that knows no features: capabilities, bind groups, shader blobs, timestamps, labels, an upload service; backends for Vulkan and Metal (later DirectX);
   - a render graph that owns resource state for images and buffers, compute and graphics, transient resources, culling and exports;
   - feature modules (shadows, sky, fog, terrain, vegetation, grass, post; later clouds and particles), each with `prepare` and `add_passes`;
   - a render-resource residency layer;
   - `scene_renderer`, driven by a `QualityProfile` (Low, Medium, High, Ultra, Mac, chosen from capabilities).
8. **Applications:**
   - `editor_core`: context, command registry, `CommandResult`, history;
   - the ImGui editor;
   - a runtime;
   - an `automation` host: headless, scenario replay, a local JSON-RPC server over reflection, and a thin stdio MCP bridge outside the engine.
9. **Single source of truth for GPU layouts:** shared Slang modules with C++ generated from reflection. This retires the seven hand-kept layouts and the push-constant tables.

## 6. Agent tooling and test design (proposal)

- **Editor command layer and automation server:**
  - The `CommandRegistry` maps a name to an argument schema, an `enabled` check and an `execute` function returning a `CommandResult`. The menu, shortcuts, panels and the server all dispatch through it; the 21 `MenuCommand`s plug in first.
  - A local-only server (named pipe or 127.0.0.1) speaks JSON-RPC with nlohmann_json.
  - The server thread only parses and queues requests. The main loop drains the queue at a fixed point, after the panels and before `ImGui::Render` (`main.cpp:1499-1505`). Captures are served after `finish_frame`. Every reply carries the frame number.
  - An external stdio MCP bridge keeps any MCP library out of the engine.
  - **First MCP tools:**
    - `editor_status`, `list_commands`, `run_command`;
    - `scene_load`, `scene_save`, `scene_new`;
    - `entity_query`, `entity_get`, `entity_set`;
    - entity create, delete, duplicate and reparent;
    - `camera_set`, `frame_entity`;
    - `play_control`, `capture_view`, `logs_tail`, `wait_frames`.
- **Scenario replay:**
  - Flags: `--scenario file.json --out dir --fixed-dt 1/60 --size WxH`.
  - Hidden window or no swapchain; fixed render size; injected clock; Play stepped with injected `FrameActions`.
  - Output: PNG files plus a log.
- **Golden-image conformance suite:**
  - 8-12 canonical scenes: noon and sunset sky, height fog with point lights, terrain with grass and shadows, masked foliage, debug views.
  - Deterministic frames: fixed time and seeds, temporal jitter off or N warm-up frames.
  - A per-backend tolerance using a perceptual metric (FLIP or PSNR), with references in Git LFS.
  - Runs on the self-hosted GPU runners: the Windows RX 7900 XTX, and later the M2 Pro.
  - The same suite produces the feature × backend parity matrix (ADR-0038 Decision 4).
- **Code map:** a script regenerates the AGENTS.md 14.1 module map and token counts, plus a per-module one-page summary, instead of hand-kept numbers that drift (`main.cpp` 1,067 against the actual 1,712). A vector-search RAG is not recommended for this C++ code base. Exact symbol search, clangd and generated summaries are cheaper and more precise.

## 7. Re-planned program (proposal for 0039:T001)

The audit suggests one change to ADR-0038's order: **move a first, cheap protocol slice ahead of the tooling.** Bookkeeping is the largest repeated cost, and every later task pays it. Milestone numbers are provisional.

| Order | Milestone (provisional) | Stage | Content | Main findings |
|---|---|---|---|---|
| 1 | M38 | audit | This report and the human's disposition (T001). | — |
| 2 | M39 | workflow v2, part 1 | Lighter protocol: no fold-forward lag, `deliver.ps1`, an evidence lint, generated status and rollups, a CI matrix split between per-PR and nightly, CTest labels, an `/objective` command with a planner agent, a shorter `/next` and AGENTS.md, notes for opencode and Cursor. Constitution amendment. | PROC-1 to PROC-7, PROC-12, PROC-13 |
| 3 | M40 | tooling, part 1 | Agent harness: `EditorContext` out of `main`, `aurore_editor_core`, `CommandRegistry` and `CommandResult`, `--scene`/New Scene, `--log-file` with a ring buffer, an injectable clock and explicit render sizes, colour readback with PNG output, RHI timestamps and labels, a generated code map. | ED-1, ED-3, ED-4, ED-7, ED-9 to ED-11, RND-6 |
| 4 | M41 | tooling, part 2 | Automation server and MCP bridge, entity get/set through component JSON, scenario replay, the first golden images on the GPU runner. | ED-2, ED-5 (interim), RND-11, PROC-8 |
| 5 | M42 | architecture, part 1 | Layering and hygiene: the ids/types split, the ECS kernel, error policy and atomic writes, logging, dense ECS type ids, a single clock, utf8 paths, dead code, legacy samples, shorter header comments. | CORE-1, CORE-5, CORE-8 to CORE-12, CORE-14, RND-10, RHI-16, RHI-17 |
| 6 | M43 | architecture, part 2 | A backend-neutral RHI: capabilities, feature state out of `Device`, bind groups with `ParameterBlock`s, layouts generated from reflection, `ShaderBlob`, push constants per pipeline, an upload service, exception-safe frames. | RHI-1 to RHI-4, RHI-7 to RHI-15, RND-2, RND-3 |
| 7 | M44 | architecture, part 3 | One frame pipeline: a full render graph, feature modules, the editor viewport on the graph, `QualityProfile`, frustum and cascade culling. | RND-1, RND-4, RND-5, RND-7, RND-8, RHI-5 |
| 8 | M45 | architecture, part 4 | Jobs and data at scale: the job-system ADR and pool, asset database and residency split, physics capacity and compound statics. A world-partition ADR is drafted, not implemented. | CORE-2 to CORE-4, CORE-6 (ADR) |
| 9 | M46 | cross-platform | Platform interface and the SDL3-or-Cocoa decision, an ImGui renderer on the RHI, macOS presets, vcpkg and scripts, a Mac CI runner; CPU tests pass on the Mac. | CORE-7, RHI-6, PROC-4, PROC-9, PROC-10 |
| 10 | M47-M49 | Metal | Metal RHI conformance and a first triangle; the scene renderer; sky, fog, terrain and vegetation parity under the golden suite. | ADR-0038 Decision 4 |
| 11 | M50 | editor UI | The redesign on the command registry: keymap, dirty flag, multi-selection, gizmo modes, panel model. | ED-8, ED-12 |

Afterwards come the deferred features (clouds, particles, spotlights, reference scene, animation) and the endgame features of ADR-0038 Decision 6.

### Quick wins (any stage that touches the area can take them)

1. Lint evidence lines over 800 characters and trim the 0038 ledger (PROC-3).
2. Write `scripts/deliver.ps1` (PROC-6).
3. Split the CI matrix between per-PR and nightly runs (PROC-5).
4. Add `--log-file` with a ring buffer, and `--scene` (ED-7, ED-10).
5. Route the Hierarchy's Undo/Redo buttons through the shared action (ED-6, after verifying it).
6. Add RHI timestamps and debug labels around each `record_*` call (RND-6).
7. Make the push-constant size per pipeline (RHI-4); add `capabilities()`, `frames_in_flight()` and the upload flush with a bounds check (RHI-7, RHI-12).
8. Add a scope guard in `render_frame` (RHI-9).
9. Add `physics/types.hpp` and move `AssetId` to core (CORE-1).
10. Add `core::fs::write_atomic` and use it for every save (CORE-9).
11. Add CPU frustum and per-cascade culling (RND-5).

## 8. Decisions for the human (0039:T001)

1. Move workflow v2, part 1 (M39) ahead of the agent tooling: a change to ADR-0038's order.
2. Protocol principles (delegated to Claude, recorded for visibility):
   - drop the `[v]` fold-forward;
   - generate state and rollups;
   - keep evidence as links;
   - fold documentation-only steps into code PRs;
   - split CI between per-PR and nightly.

   The constitution amendment itself lands in M39.
3. Confirm the scope of M39 and its first tasks (the next bundle T001 prepares).
4. Later gated choices, decided in each stage's first task:
   - colour readback and PNG output;
   - the local IPC trust boundary;
   - persistent entity GUIDs;
   - job-system technology;
   - SDL3 or Cocoa;
   - the world partition.

## 9. Caveats

- The token and time shares, the fog memory figure and the Hierarchy undo bug are unverified hypotheses.
- Line numbers refer to `d8593ef`.
- Effort sizes are rough.
- The report does not re-validate delivered milestones.
