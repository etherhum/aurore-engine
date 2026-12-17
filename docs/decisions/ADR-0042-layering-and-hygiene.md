# ADR-0042: Layering, error policy and crash-safe saves (M42)

Status: ACCEPTED (2026-12-17)

- **Approval evidence:** the human's decision batch of 2026-12-17 (`/objective` "architecture and cleanup (M42-M45)"), recorded verbatim in [0043 spec](../../.specify/specs/0043-architecture-layering/spec.md#objective-and-decision-batch). Answers: D1 "Full audit split" and, on the redraft, D1a "Yes, as redrafted (Recommended)".
- **Research:** [0043 research](../../.specify/specs/0043-architecture-layering/research.md); audit findings CORE-1, CORE-5, CORE-8 to CORE-12, CORE-14, CORE-15, RND-10, RHI-16, ED-6 ([audit](../audit/2026-12-codebase-audit.md)).
- **Amends:** [ADR-0008](ADR-0008-ecs-storage.md) (type ids and module content), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (save commit protocol). Program: [ADR-0038](ADR-0038-agentic-foundation-program.md) Decision 2 (broad cleanup with guard-rails).

## Context

The ECS links the asset library and the physics backend publicly, and the asset library links the RHI publicly. So every user of a component depends on the renderer, and `scene/terrain.hpp` reaches the RHI through `assets/height_image.hpp`. Error handling mixes 168 thrown exceptions with 68 `std::expected<_, std::string>` returns. Only one writer is atomic, and a scene save writes its sidecars and then the scene with no commit point. `path.string()` appears 115 times and causes KI-0023 (non-ASCII project paths). Logging exposes spdlog in a public header and builds a string and takes a lock on every call. Two legacy samples keep a second shader permutation alive. The M43 Metal preparation and the M46 macOS port need a clean, platform-neutral base first.

## Problem

Which module boundaries, error policy and save protocol should the engine adopt before M43 changes the RHI?

## Options

- **Module split:** (a) minimal (move ids and types only); (b) an `ecs` kernel on `core` only plus a new `world` module, with `scene` kept for I/O; (c) the audit's full split (`world`, `procedural`, `scene_io`).
- **`AssetId`:** (a) `core::AssetId` with its JSON conversion, renamed everywhere by script; (b) `core::AssetId` plus a permanent `assets::AssetId` alias; (c) split `assets` now (CORE-4, M45).
- **Error policy:** (a) `std::expected<T, core::Error>` at module boundaries, exceptions only for broken invariants and fatal states; (b) exceptions everywhere; (c) no exceptions.
- **Save protocol:** (a) per-file atomic writes; (b) content-addressed sidecars and an atomic scene replace; (c) one container file.
- **Legacy samples:** (a) retire four, keep five; (b) port them to `SceneRenderer`; (c) retire all but one.

## Decision

1. **Layering.** Dependencies point down only. Option (c), the audit's full split:
   - `aurore_ecs` is the kernel (entity, registry, view, sparse set, GUID, name) and links `aurore_core` only.
   - A new `aurore_world` (namespace `aurore::world`) holds the components, hierarchy, world transform, terrain and vegetation data and eligibility rules.
   - A new `aurore_procedural` (namespace `aurore::procedural`) holds generation: terrain noise, vegetation scattering and later generators; it depends on `world`, never on I/O.
   - `aurore_scene` becomes `aurore_scene_io` (directory `engine/scene_io`, namespace `aurore::scene_io`, headers `aurore/scene_io/*`): serialization, migration, sidecars and the `Scene` document. The rename is a scripted, behavior-free PR of its own.
   - A header-only `aurore_physics_types` target holds shapes, `MotionType`, `BodyDesc` and the fixed tick. `HeightImage` leaves `assets`.
   - A CTest fails if `ecs`, `world`, `procedural`, `scene_io` or `simulation` link `rhi`, `assets` or `materials`, or if `world` links `procedural` or `scene_io`.
2. **`AssetId`** becomes `core::AssetId` (option a). `core` gains `nlohmann_json` as a public header dependency; it is already a project dependency, so nothing new enters vcpkg.
3. **ECS kernel** (amends ADR-0008): sequential per-process type ids, pools in a vector, `const` access that never inserts, and views that iterate the smallest pool with cached pool pointers and no allocation. Sparse sets stay. Ids are per process: if plugins or DLLs ever arrive, this is revisited.
4. **Error policy** (option a): `std::expected<T, core::Error>` (`{code, message}`) for expected failures at module boundaries (I/O, parsing, validation, import). Exceptions or asserts only for broken invariants and fatal states (device lost, out of memory). M42 converts scene save/load, sidecars, metadata and project files; other modules convert when a task touches them.
5. **Saves** (option b, amends ADR-0009): `core::fs::write_atomic` writes a temp file in the target directory, flushes it, then replaces the target (`MoveFileExW` with `REPLACE_EXISTING | WRITE_THROUGH` and a bounded retry on sharing violations; POSIX `rename` with `fsync` later). Sidecars are named after a 64-bit hash of their bytes and written first; the scene is replaced atomically last; sidecars only the previous scene referenced are deleted afterwards. The scene already stores sidecar names, so there is no schema version change. The first save of an existing scene renames its sidecars once.
6. **Sidecar formats are unchanged** (CORE-15 closed): `.veg` is already versioned and little-endian; `.r16` and `.splat` stay raw by ADR-0035's interop choice. Their byte layouts are documented. The Jolt cross-platform determinism flag is decided at Metal parity (M47+).
7. **Core services.** `aurore/core/logging.hpp` no longer includes spdlog: cached category handles, a cheap level check, `std::format_string` formatting into one non-template writer, a runtime level (`--log-level`) and compile-time stripping (`AURORE_LOG_ACTIVE_LEVEL`). Paths meet text only through `core::to_utf8` and `core::path_from_utf8`; MSVC builds with `/utf-8`; a check rejects new `path.string()` calls in `engine/`. Shared `core::is_finite` and wide-string helpers replace the copies.
8. **Samples** (option a): `textured_mesh_demo`, `pbr_demo`, `scene_demo` and `physics_demo` are retired, with the `INSTANCED_TRANSFORM=0` permutation and `PhysicsBackend::step(float)`, so `TickClock` is the only fixed-step clock. `triangle_demo` (the Metal bring-up smoke), `lighting_demo`, `platform_demo`, `volume_demo` and `atmosphere_check` stay. `HotReloadWatcher` stays for the editor's future shader hot reload.
9. **Test fakes.** Shared `FakeDeviceBase` and `FakeCommandListBase` with no-op defaults, so adding a `Device` call touches one fake. RHI headers keep contracts, not history.
10. **Out of M42:** RHI-9, RHI-12 and the `ShaderStage` merge (RHI-17) move to M43; the generation pool of RHI-17 is dropped (ids are 64-bit and never reused). `FrameAllocator`, `TrackedAllocator` and `JobSystem` stay until ADR-0045 decides. ED-6 is already fixed.

## Consequences

- Every component user stops depending on the renderer; compile and link graphs shrink; M46 can build `core`, `ecs`, `world` and `scene` on the Mac without the RHI.
- About 2,000 references are renamed by script (`ecs::` to `world::` or `procedural::`, `assets::AssetId` to `core::AssetId`), plus the `scene` to `scene_io` rename (`scene.hpp` has 69 includers), in behavior-free PRs with nothing else open on those files.
- `Scene::save` and `Scene::load` change signature (about 160 call sites). A crash during a save always leaves the previous scene loadable.
- Logging call sites keep their macros; format strings are checked by `std::format` instead of fmt.
- The golden suite (zero tolerance) guards the sample and shader cleanup.

## Rejected alternatives

- Minimal split: `ecs` would keep domain types and `scene` would keep mixing I/O with generation.
- Kernel plus `world` only (the research's recommendation): less churn, but generation would stay mixed with world data and `scene` would keep a name that no longer says what it holds; the human preferred the full split (2026-12-17).
- A permanent `AssetId` alias: two names for one type forever.
- Exceptions everywhere: error paths stay invisible in signatures. No exceptions: nlohmann, Jolt and the standard library throw.
- Per-file atomicity alone: a crash between files can pair a new sidecar with an old scene. A single container: a format change that loses raw `.r16` interop.

## Future reconsideration criteria

- Plugins or dynamic libraries arrive (per-process type ids).
- World partition (ADR from M45) needs chunked files in `scene_io`.
- C++26 reflection reaches MSVC and Apple Clang (CORE-13).
