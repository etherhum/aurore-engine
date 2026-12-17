# Research: 0043 - Layering and hygiene (M42)

Status: planner slice for the `/objective` "architecture and cleanup (M42-M45)" (2026-12-17). Scope: the audit's M42 findings ([audit](../../../docs/audit/2026-12-codebase-audit.md) sections 4.3, 5, 7), re-verified at 9faa7d1. Program frame: [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) Decision 2 (broad cleanup with guard-rails: scenes migrate, tests stay green, an ADR the human approves per large change).

## Re-verified findings

The audit was taken at d8593ef. Line numbers below are current. Includer counts come from the generated [code map](../../../docs/architecture/code-map.md).

| ID | Still present? | Current evidence | Change size |
|---|---|---|---|
| CORE-1 | Yes | `engine/ecs/CMakeLists.txt:11-16` links `aurore_assets` and `aurore_physics` PUBLIC; `engine/assets/CMakeLists.txt:43-48` links `aurore_rhi` and `aurore_materials` PUBLIC. `components.hpp:3,6` includes `asset_id.hpp` and the whole `physics_backend.hpp` for `MotionType` and `Shape`. New: `scene/terrain.hpp:9` includes `assets/height_image.hpp` (a plain CPU struct) and gets `aurore_assets` only through `ecs`, so cutting `ecs` alone leaves `scene` on the RHI. `scene/vegetation.hpp:10` includes `physics_backend.hpp` for `BodyDesc`. | M. `components.hpp` has 87 includers, `asset_id.hpp` 54; `AssetId` appears 922 times in 110 files. |
| CORE-5 | Yes | `registry.hpp:87-134`: `has`/`get` hash `std::type_index` in an `unordered_map`; `mutable_pool` inserts on read. `view.hpp:28-110`: the constructor fills a `candidates_` vector and each dereference calls `pool_for<Ts>()` again. No const view. | M. `registry.hpp` 54 includers, `view.hpp` 41; `View<` used 101 times in 42 files. No benchmark exists in `tests/`. |
| CORE-8 | Yes, worse | Two accumulators: `jolt_physics_backend.cpp:469-485` (`step(float)`) and `simulation/src/tick_clock.cpp:10-34`. The editor's Play uses `TickClock` + `step_one_tick`; `step(float)` is reached only by `PhysicsSync::step` (`physics_sync.cpp:88-94`), called by `samples/physics_demo` and about 100 test calls. `to_wide` copied 3 times (`win32_window.cpp:24`, `win32_file_dialog.cpp:21`, `shader_compiler.cpp:34`); a local `finite`/`is_finite` exists 14 times (editor, lighting, scene, scene_renderer, physics, assets). | S/M (test churn) |
| CORE-9 | Yes | 168 `throw std::` in `engine/` against 68 `std::expected<_, std::string>` (all in `scene` and `assets/height_image`). Only `assets::write_file_atomic` (`asset_metadata.cpp:26-49`) is atomic; it uses `std::filesystem::rename` without a flush. In-place writes: `scene.cpp:201`, `terrain.cpp:111`, `vegetation.cpp:266`, `asset_metadata.cpp:173`. `Scene::save` writes sidecars first, the scene last, with no commit point. | S/M |
| CORE-10 | Yes | `component_serialization.cpp:471-763` `component_registry()` is 292 lines; `scene.cpp:209-395` `Scene::load` is 186 lines; `scene.cpp:124-129` resolves parents with `std::find` per entity (O(N^2)). | M |
| CORE-11 | Partly | Fixed since the audit: file sink and ring (0041:T004). Still: `logging.hpp:9` includes `spdlog/spdlog.h` publicly; each `AURORE_LOG_*` builds a `std::string`, calls `spdlog::get` (registry lock) and copies a `shared_ptr` (`logging.cpp:109-124`); level fixed at trace (`logging.cpp:92,121`); no compile-time stripping. 333 log calls in 50 files; 3 tests attach spdlog sinks directly. | S |
| CORE-12 | Yes, partly stale | `ecs` holds `Light`, `Camera`, `CharacterController`, `RigidBody`, `Collider`, `Terrain`, `Vegetation`. `scene` mixes I/O with noise generation (`terrain.cpp:40-107`), scattering (`vegetation_scatter.cpp`) and eligibility rules. `ecs.cpp` is no longer empty (it holds GUID creation, M41); `ecs/ecs.hpp` and `scene/scene_module.{hpp,cpp}` are still empty placeholders. | M/L: 1,091 qualified `ecs::<component>` references in 120 files; 123 includes of the three domain headers. |
| CORE-14 | Yes, a live bug | 115 `.string()` calls in `engine/`, `samples/`, `tools/` (assets 43, scene 27, samples 23, shader_system 9). [KI-0023](../../../docs/known-issues.md) is this bug: a project path outside the code page fails with "No mapping for the Unicode character". A private `to_utf8`/`from_utf8` pair exists only in `gltf_mesh_importer.cpp:64-72`. No `/utf-8` compiler flag. | S/M (mechanical) |
| CORE-15 | Mostly stale | `.veg` already has a header (`AVEG` magic, version, record size, count) with explicit little-endian I/O (`vegetation.cpp:141-258`). `.r16` is explicit little-endian raw (`terrain.cpp:502-506`), by design for import interop ([ADR-0035](../../../docs/decisions/ADR-0035-terrain-layered-materials.md)); `.splat` is raw RGBA8 (no byte order). Sizes are validated against `sample_count`. No `JPH_CROSS_PLATFORM_DETERMINISTIC` in `physics/CMakeLists.txt`. | None needed, or S (doc) |
| RND-10 | Yes | `INSTANCED_TRANSFORM=0` is loaded only by `textured_mesh_demo` and `pbr_demo` (`pbr_demo/main.cpp:262-276`); the renderer uses `=1` (`scene_renderer.cpp:295,382,385`). 11 `#if INSTANCED_TRANSFORM` sites in `textured_mesh.frag.slang`, 8 in `lit_common.slang`; the fragment permutation space is 32. `scene_demo`, `physics_demo`, `triangle_demo`, `volume_demo`, `atmosphere_check` carry their own shaders. `HotReloadWatcher` has no consumer except `textured_mesh_demo`. | S/M |
| RHI-16 | Yes | `tests/counting_device.hpp` is 1,152 lines; 3 fake `Device`s (`counting_device.hpp:29`, `null_device.hpp:18`, `test_material_instance.cpp:17`) and 6 fake `CommandList`s (`counting_device.hpp:761,901`, `test_grass.cpp:592`, `test_scene_renderer_frame.cpp:26`, `test_terrain_drawing.cpp:311`, `test_vegetation_drawing.cpp:311`). `Device` has 38 virtuals. Stale comment at `sync.hpp:80-83`. | S |
| RHI-17 | Yes | `ShaderStage` in `rhi/pipeline.hpp:13` and `shader_system/compiled_shader.hpp:16`. Handles are 64-bit ids from monotonic counters (`vulkan_resources.cpp:335`, `vulkan_pipeline.cpp:407`), never reused, so a stale handle misses the map: no aliasing bug, only hash lookups. | S; fits M43 (ShaderBlob, RHI-3) |
| ED-6 | No (fixed) | The Hierarchy buttons set `MenuCommand::Undo/Redo` (`hierarchy_panel.cpp:119-128`), dispatched through `run_command` (`editor_app.cpp:1720-1721`) to `undo_action`, which calls `finish_stroke` and `rebuild_play_terrain` (`editor_app.cpp:874-889`). | None; close it |
| RHI-9 | Yes | `vulkan_device.cpp:921` resets the fence; an exception from `record_commands` (`:970`) leaves it unsignaled, the acquired image unpresented and `image_available_semaphore` signaled but never waited. | S; fits M43 |
| RHI-12 | Yes | `vulkan_resources.cpp:969-975`: map, `memcpy` at `offset` with no bounds check, unmap, no `vmaFlushAllocation`. `kMaxFramesInFlight = 2` is private (`vulkan_frame_context.hpp:19`). | S; fits M43 |

Dead code seen in passing: `rhi::BufferBarrier` (`sync.hpp:74`, no user; belongs to M44's state tracking), `FrameAllocator`/`TrackedAllocator`/`JobSystem` (tests only; `AURORE_TRACKED_ALLOCATOR_ENABLED` keys on `CMAKE_BUILD_TYPE`, which is empty under multi-config generators, `core/CMakeLists.txt:31-33`).

## External research

1. **Module layering.** Unreal splits each module's dependencies into public (needed by its public headers) and private (needed only by its `.cpp` files), prefers private dependencies to cut compile times, and recommends forward declarations to move dependencies from public to private ([module properties](https://dev.epicgames.com/documentation/en-us/unreal-engine/module-properties-in-unreal-engine), [modules](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-modules)). For Aurore: a CMake `PUBLIC` link is the analogue of a public dependency; `ecs` exposing `assets` publicly is what drags the RHI into every ECS user.
2. **Dense ECS type ids.**
   - EnTT's `type_index` hands out sequential runtime ids, "not guaranteed to be stable across different runs". Its docs warn about two libraries loaded at runtime that share a fully qualified type name, and about plugin systems ([EnTT core docs](https://raw.githubusercontent.com/skypjack/entt/master/docs/md/core.md)).
   - Bevy's `ComponentId` wraps a `usize` index used directly as the sparse-set index. Recent versions allocate it from an atomic counter, and `TypeId` lookups happen only at registration ([ComponentId](https://docs.rs/bevy_ecs/0.14.2/bevy_ecs/component/struct.ComponentId.html), [register.rs](https://docs.rs/crate/bevy_ecs/latest/source/src/component/register.rs)).
   - Aurore links statically (no plugins), so a process-wide sequential id per type is safe. ADR-0008 already rejected EnTT as a dependency.
3. **Error policy.** The C++ Core Guidelines reserve exceptions for a function that cannot do its task, not for normal control flow ([E: Error handling](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#S-errors)). P0709 separates programming bugs (contract violations, which should not be reported as recoverable errors) from recoverable errors ([P0709R4](https://www.open-std.org/JTC1/SC22/wg21/docs/papers/2019/p0709r4.pdf)). `std::expected<T, E>` (C++23, [P0323R12](https://www.open-std.org/JTC1/sc22/wg21/docs/papers/2022/p0323r12.html)) carries the reason a value is missing. Common engine practice is `expected` for I/O, parse and validation failures at module boundaries; exceptions or asserts for broken invariants and fatal device states.
4. **Atomic replace on Windows and POSIX.**
   - `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING` replaces an existing target; `MOVEFILE_WRITE_THROUGH` makes the call return only once the move reaches the disk ([MoveFileExW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-movefileexw)). Microsoft's page never calls the rename atomic, but a same-volume rename swaps the directory entry.
   - `ReplaceFileW` preserves the replaced file's ACLs, creation time and streams, does not support `REPLACEFILE_WRITE_THROUGH`, needs an existing target and reports three partial-failure states ([ReplaceFileW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-replacefilew)).
   - MSVC's `std::filesystem::rename` calls `MoveFileExW(MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING)` with no write-through ([microsoft/STL filesystem.cpp](https://github.com/microsoft/STL/blob/main/stl/src/filesystem.cpp)), so today's helper can fall back to a non-atomic copy across volumes.
   - POSIX `rename` must be atomic, and the new name stays visible throughout ([POSIX rename](https://pubs.opengroup.org/onlinepubs/9799919799/functions/rename.html)). For macOS (M46), fsync the file before the rename and the directory after it.
   - Recommended helper: write a uniquely named temp file in the target's directory, flush it (`FlushFileBuffers` / `fsync`), then call `MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH)` / `rename`, retrying briefly on a sharing violation.
5. **spdlog.** `SPDLOG_ACTIVE_LEVEL` strips calls below the level at compile time, but only through the `SPDLOG_*` macros; it must be visible in every translation unit (a compile definition), and the runtime level still applies ([spdlog FAQ](https://github.com/gabime/spdlog/wiki/0.-FAQ)). Aurore's macros call `Log::category()->x()`, so stripping needs Aurore's own `AURORE_LOG_ACTIVE_LEVEL`. To keep spdlog out of `logging.hpp`, format with `std::format_string` (C++20) into one non-template `Log::write(level, category, text)`, after a cheap level check on a cached category handle. No call site uses fmt-only features: there are no `fmt::` uses and no custom formatters.
6. **UTF-8 paths.** On Windows, `path::string()` converts to the active code page and can fail or lose data. `u8string()` is always UTF-8 and returns `std::u8string` (`char8_t`) since C++20, so a `std::string` bridge needs a copy or a reinterpret ([cppreference path::string](https://en.cppreference.com/w/cpp/filesystem/path/string)). P2319 proposes deprecating `string()` for this reason ([P2319R4](https://open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2319r4.html)). Policy: `core::to_utf8(path) -> std::string` and `core::path_from_utf8(std::string_view)` everywhere text meets a path (logs, JSON, UI), `wstring()` for Win32 calls, and a CI grep that rejects new `.string()` on paths in `engine/`.
7. **Physics determinism.** Jolt is deterministic on the same binary and platform by default. `JPH_CROSS_PLATFORM_DETERMINISTIC` attempts determinism across platforms (Windows x64 to Apple ARM64) for a documented cost of about 8%, and asks the application to avoid platform-dependent math ([Jolt build README](https://jrouwe.github.io/JoltPhysics/md__build_2_r_e_a_d_m_e.html)). Nothing in M42 needs it. Decide when cross-platform replays or golden Play scenarios on the Mac (M47+) require it.

## Decisions for the human

**D1. Target module split for M42 (CORE-1, CORE-12; module ownership).**
- (a) Minimal. `AssetId` moves to core; a header-only physics types target; `HeightImage` leaves `assets`. Domain components stay in `ecs`. Result: `ecs` and `scene` no longer reach the RHI, but `ecs` keeps domain types. About 3 days, low churn.
- (b) Kernel plus world (recommended). As (a), plus a new `aurore_world` (namespace `aurore::world`) holding the components, terrain/vegetation data, hierarchy, world transform, eligibility rules and procedural generation (noise, scattering). `ecs` becomes the kernel (entity, registry, view, GUID, name) on `core` only. `scene` keeps I/O: serialization, migration, sidecars, `Scene`. It matches audit section 5 without multiplying modules. The cost is a scripted namespace move of about 1,091 references in 120 files, done in one PR with no behavior change.
- (c) Full audit split: `world`, `procedural` and `scene_io` (renaming `scene`). Purest, but `scene.hpp` has 69 includers on top of (b)'s churn, and `procedural` would start with two files. Revisit `procedural` when world partition (M45) or map import adds generators.

**D2. Where `AssetId` lives (data model, module ownership).**
- (a) `core::AssetId` (recommended), with JSON conversion beside it: `core` gains `nlohmann_json` as a public header dependency. It is already a project dependency, so nothing new enters vcpkg. A scripted rename (922 uses) removes `assets::AssetId`. Unreal keeps `FGuid` in Core for the same reason.
- (b) `core::AssetId` plus a permanent alias `assets::AssetId = core::AssetId`. Zero churn, two names for one type.
- (c) Keep it in `assets` and split `assets` into a CPU part and a GPU part now. This is CORE-4 (M45) pulled forward: too large for M42.

**D3. Error-handling policy (public API, recorded in a new ADR).**
- (a) Recommended. Use `std::expected<T, core::Error>` for expected failures at module boundaries: I/O, parsing, validation, import. `core::Error` holds `{code, message}`, so the automation/MCP layer can return stable codes. Use exceptions or asserts only for broken invariants and fatal states (device lost, out of memory). Applied in M42 to scene save/load, sidecars, metadata and project files; other modules convert when touched. `Scene::save/load` change signature (about 160 call sites in editor and tests).
- (b) Formalize exceptions everywhere with a typed hierarchy. Least churn; error paths stay invisible in signatures, and the existing `expected<_, std::string>` code becomes the exception.
- (c) No exceptions (Unreal-style). Rejected: nlohmann, Jolt and the standard library throw, and `VK_CHECK` is built on them.

**D4. Crash-consistent scene save (behavior; file names on disk).** Per-file atomic writes alone still allow a new sidecar beside an old scene.
- (a) Per-file atomicity: write every file through `write_atomic`, the scene last. Simple; a crash between files can pair a new `.r16` with an old scene. The size check catches only a changed sample count.
- (b) Recommended. Content-addressed sidecars: name each sidecar after a 64-bit hash of its bytes (`level.terrain0.<hash16>.r16`). Write the sidecars first, atomically replace the scene, then delete the sidecars only the previous scene referenced. The scene already stores sidecar names (`heights_file`, `instances_file`), so there is no format version or migration. Unchanged data keeps its name (no Git churn after the first save). The first save of each existing scene renames its sidecars once.
- (c) Single container: fold the scene and sidecars into one archive file. This is a format change with migration and loses the raw `.r16` interop.

**D5. Sidecar format (CORE-15).**
- (a) Recommended. No format change: `.veg` is already versioned and little-endian; `.r16`/`.splat` stay raw by ADR-0035's interop choice, with sizes checked against `sample_count`. Document the byte layouts in the scene format docs and close CORE-15. Defer the Jolt determinism flag to M47+.
- (b) Add a header to `.r16`/`.splat` (scene v7 with migration). Robust against stray files, but breaks raw interop for saved files.

**D6. Legacy samples (RND-10).**
- (a) Recommended. Retire `textured_mesh_demo`, `pbr_demo`, `scene_demo` and `physics_demo`, drop the `INSTANCED_TRANSFORM=0` permutation (fragment space 32 to 16, vertex 2 to 1) and its `#if` branches. Keep `triangle_demo` as the minimal RHI smoke test for the Metal bring-up (M47), `lighting_demo` (on `SceneRenderer`), `platform_demo`, and the two research tools (`volume_demo`, `atmosphere_check`). The editor and golden suite cover the retired paths. Side effect: `HotReloadWatcher` loses its only consumer. Keep it, since the editor will want shader hot reload, or delete it (sub-choice; recommend keep).
- (b) Port them to `SceneRenderer`: they would duplicate the editor, at M cost.
- (c) Retire every sample except `platform_demo`: this loses the Metal triangle and the research tools.

**D7. Unused `FrameAllocator`/`TrackedAllocator`/`JobSystem` (CORE-3 overlap).**
- (a) Recommended. Keep them until M45's job-system ADR decides adopt or delete (a frame allocator is a natural job-system companion). Fix only the multi-config `CMAKE_BUILD_TYPE` test.
- (b) Delete them now: saves about 400 lines and may be re-added in M45.

**D8. Placement of RHI-9, RHI-12, RHI-17 (scope).**
- (a) Recommended. Move them to M43's first light batch: frame lifecycle, upload flush and `frames_in_flight()` go with `capabilities()` (RHI-7) and the upload service (RHI-8). The `ShaderStage` merge goes with `ShaderBlob` (RHI-3). Drop the generation-pool part of RHI-17: monotonic, never-reused 64-bit ids already reject stale handles.
- (b) Take RHI-9/RHI-12 in M42 as a separate Vulkan-slice task. They are real hazards (KI-0018), but this mixes slices in a CPU-side milestone.

Internal choices that need no decision (recorded in the plan): sequential per-type ECS ids, a `std::vector` of pools, cached pool pointers in `View`, `const` access without insertion, and add/remove hooks deferred until a consumer exists (KI-0007). Logging: `AURORE_LOG_ACTIVE_LEVEL` defaults to trace in Debug and info in Release, plus an editor `--log-level` flag. UTF-8 helpers in `core`, the `/utf-8` MSVC flag, and a CI grep against `.string()`.

## Draft task breakdown

Ordered so each task removes code the next would otherwise port. CTest labels follow `tests/CMakeLists.txt:194-219` (derived from includes).

- **T001: Retire legacy samples and keep one fixed-step clock** (RND-10, CORE-8 clock). Weight: heavy (shader change, golden run). Depends on: approved batch (D6).
  - Scope: delete four samples (per D6) and their CMake and doc references (`docs/setup/windows.md`, `scripts/test_ci_change_scope.ps1`). Remove `INSTANCED_TRANSFORM=0` from `textured_mesh.*.slang`, `lit_common.slang`, `shadow_depth.vert.slang` and their `.json`. Remove `PhysicsBackend::step(float)` and `PhysicsSync::step`, porting tests to `step_one_tick`/`TickClock`.
  - Acceptance: one accumulator (`TickClock`); no shader references `INSTANCED_TRANSFORM=0`; renderer output unchanged.
  - Validation: `ctest --preset msvc-debug -L physics -L simulation -L shader_system -L scene_renderer`; affected golden cases locally (full local suite if the visual scope is uncertain, ADR-0040 Decision 7).
- **T002: Split ids and types so `ecs` and `scene` never reach the RHI** (CORE-1). Weight: heavy. Depends on: T001, D1, D2.
  - Scope: `core/asset_id.hpp` (+ JSON, hash); `physics/types.hpp` (shapes, `MotionType`, `BodyDesc`, `kFixedTickSeconds`) as an INTERFACE target; `HeightImage` moved out of `assets`. `ecs` links `core` (+ physics types); `scene` links what it uses explicitly. Add a CTest that fails if `aurore_ecs`, `aurore_scene` or `aurore_simulation` link `aurore_rhi`/`aurore_assets`/`aurore_materials` (CMake target property check).
  - Acceptance: `components.hpp` no longer includes `physics_backend.hpp`; the dependency test passes; scenes load unchanged.
  - Validation: full `ctest --preset msvc-debug` (87 and 54 includers); clang-asan for the move.
- **T003: ECS kernel with dense type ids** (CORE-5). Weight: heavy. Depends on: T002.
  - Scope: `registry.hpp`, `view.hpp`, `sparse_set.hpp`. Sequential type ids; pools in a vector; `const` `has/get/view` that never insert; `View` iterating the smallest pool with cached pool pointers and no allocation. Add a Catch2 `[!benchmark]` case (10k and 100k entities; has/get/3-component view), with the numbers recorded in `plan.md`.
  - Acceptance: no `type_index`/`unordered_map` on the hot path; benchmark before/after recorded; behavior unchanged.
  - Validation: `ctest --preset msvc-debug -L ecs -L scene -L simulation`, then the full suite; clang-asan.
- **T004: World module** (CORE-12). Weight: heavy (mechanical, wide). Depends on: T003, D1.
  - Scope (per D1-b): `engine/world` with the components, terrain/vegetation data, hierarchy, world transform, eligibility rules, noise and scattering. A scripted `ecs::` to `world::` rename. Delete `ecs/ecs.hpp` and `scene/scene_module.*`; regenerate the code map.
  - Acceptance: `ecs` holds only the kernel; `scene` holds only I/O; no behavior change (identical saved JSON on the Sandbox scenes).
  - Validation: full `ctest --preset msvc-debug`; byte-compare a Sandbox scene save before and after.
- **T005: Error policy, atomic writes and scene I/O** (CORE-9, CORE-10, CORE-15 disposition). Weight: heavy (public API, save behavior, ADR). Depends on: T004, D3, D4, D5.
  - Scope: an ADR for the error policy and the save commit protocol; `core::Error`; `core::fs::write_atomic` (Windows now, a POSIX branch compiled later); sidecar commit per D4.
  - Scope, continued: `Scene::save/load` return `expected` and are split into helpers; a parent map replaces `std::find`; `component_registry()` is split per component; `assets::write_file_atomic` is replaced.
  - Acceptance: a fault-injection test (failure after any file write) leaves the previous scene loadable; round-trips green; v1-v6 migration tests green.
  - Validation: `ctest --preset msvc-debug -L scene -L assets -L editor`. Live editor check: save and reload a terrain + vegetation scene on a temp Sandbox copy and read the log.
- **T006: Core services: logging, UTF-8 paths, shared helpers** (CORE-11, CORE-14, CORE-8 helpers). Weight: heavy (48 + 50 files, GUI check for KI-0023). Depends on: T005 (it edits the same scene files).
  - Scope, logging: `logging.hpp` without spdlog (cached category handles, `std::format_string`, runtime level, `--log-level`, `AURORE_LOG_ACTIVE_LEVEL`); the 3 sink-attaching tests move to the log ring.
  - Scope, helpers: `core::to_utf8`/`path_from_utf8`/`utf8_to_wide` and `core::is_finite`, replacing the 115 `.string()`, 3 `to_wide` and 14 `finite` copies; `/utf-8`; a CI grep against `.string()` in `engine/`.
  - Acceptance: KI-0023's reproduction opens a project under a U+754C path; no `spdlog` include outside `core/src`.
  - Validation: full `ctest --preset msvc-debug`; a Release build (stripping); a live editor run on a non-ASCII temp Sandbox path (closes KI-0023).
- **T007: Shared RHI test fakes and contract-only RHI comments** (RHI-16). Weight: light. Depends on: none (before M43).
  - Scope: `tests/fake_rhi.hpp` with `FakeDeviceBase`/`FakeCommandListBase` (no-op defaults), adopted by the 3 fake devices and 6 recorders. History comments in `engine/rhi/include` are reduced to contracts (`sync.hpp:80-83`).
  - Acceptance: adding a `Device` virtual touches one fake; `counting_device.hpp` shrinks substantially.
  - Validation: `ctest --preset msvc-debug -L rhi -L scene_renderer -L materials`.
- **T008: M42 convergence**. Weight: heavy. Depends on: T001-T007.
  - Scope: code vs spec/plan/tasks; the full local matrix (msvc-debug, clang-asan, Release, whole-tree clang-tidy); the audit disposition (ED-6 closed, CORE-15 per D5, RHI-9/12/17 moved per D8); known-issues and debt updates.
  - Human demo: `./scripts/dev.ps1 editor -Scene <terrain scene>` on a temp Sandbox copy under a non-ASCII folder. Edit the terrain, save (content-hashed sidecars appear and old ones are removed), reload and enter Play. `--log-level debug --log-file <path>` shows the filtered log. `ctest -L ecs` prints the benchmark numbers. The dependency test shows that `ecs`/`scene` link no RHI. Needs a real GPU; Debug build.

## Risks

- The namespace and `AssetId` renames (about 2,000 references) collide with any parallel branch. Run them as scripted, behavior-free PRs, with nothing else open on the same files.
- `std::format` checks format strings at compile time like fmt, but small specifier differences can surface at 333 call sites. Build every preset, including clang, before merging T006.
- Sequential type ids are per process. If plugins or DLLs ever arrive, ids diverge across modules (EnTT's caveat). Record it in the ADR-0008 amendment.
- Windows Defender or the indexer can hold the target briefly, so `MoveFileExW` may fail with a sharing violation. `write_atomic` needs a bounded retry, and the fault-injection test should cover it.
- The first save after T005 renames the Sandbox sidecars once (a Git diff in `projects/Sandbox`).
- T001 changes shared shaders. Even with the `=1` path unchanged in intent, the golden cases must be run locally before the PR.
- Not verified here: ECS and logging costs (no benchmark or profile exists yet; T003 measures them), and whether `HotReloadWatcher` is planned for the editor.
