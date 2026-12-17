# Plan: 0043 - Layering and hygiene (M42 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Authority and starting boundary

- [ADR-0042](../../../docs/decisions/ADR-0042-layering-and-hygiene.md) owns the design; [research.md](research.md) holds the re-verified findings and sources.
- Starts on `main` after M41 (9faa7d1). Nothing else may be open on the renamed files while T002, T004 and T004b run (about 2,000 scripted references plus the `scene_io` rename).

## Order and slices

1. **T001 legacy samples and one clock** first: it deletes code the later tasks would otherwise port (`INSTANCED_TRANSFORM=0`, `PhysicsBackend::step(float)`, four samples). Shared shaders change, so the golden suite runs locally.
2. **T002 ids and types:** `core/asset_id.hpp` (+ JSON, hash), `aurore_physics_types` (INTERFACE: shapes, `MotionType`, `BodyDesc`, fixed tick), `HeightImage` moved to `core` or `scene`. The dependency CTest reads the link closure of `aurore_ecs`, `aurore_scene` and `aurore_simulation` from a CMake-generated file.
3. **T003 ECS kernel:** sequential type ids, `std::vector` of pools, cached pool pointers in `View`, `const` access. A Catch2 `[!benchmark]` case (10k and 100k entities; `has`, `get`, a 3-component view) is run before and after, and the numbers are recorded in the task evidence.
4. **T004 world and procedural modules:** a scripted `ecs::` to `world::` move, generation (`terrain.cpp:40-107`, `vegetation_scatter.cpp`) into `procedural`; `ecs/ecs.hpp` and `scene/scene_module.*` deleted; Sandbox scenes saved before and after must be byte-identical.
5. **T004b `scene` to `scene_io`:** a scripted rename of the target, directory, namespace and include paths (69 includers of `scene.hpp`), nothing else in the PR.
6. **T005 error policy and saves:** `core::Error`, `core::fs::write_atomic` (temp file in the target directory, `FlushFileBuffers`, `MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH)`, bounded retry on sharing violations), content-addressed sidecars (`<scene>.<role>.<hash16>.<ext>`), scene replaced last, stale sidecars removed after. A fault-injection seam in the writer fails after the Nth write. As built: the role is `terrain` or `vegetation` without the file-local entity id, so a reordered save keeps unchanged names; `load_project`, `load_or_create_sidecar` and `compute_content_hash` return `expected`, while `write_material_file` and `AssetManager` keep their exceptions until a task converts the material module (Decision 4); a failed load leaves the scene unchanged.
7. **T006 core services:** logging facade (category handles cached at first use, a level check before formatting, `std::format_string`), `AURORE_LOG_ACTIVE_LEVEL` (trace in Debug, info in Release), `--log-level`; `core::to_utf8`, `core::path_from_utf8`, `core::utf8_to_wide`, `core::is_finite`; `/utf-8`; `scripts/check_path_strings.ps1` wired into the state or format checks. As built: the facade keeps spdlog behind `core/src` (console, ring and file sinks unchanged) and the level names the log prints ("warning", "critical"); `--log-level` also accepts "warn" and "fatal"; `scene_path_to_text`/`scene_path_from_text` (editor) are replaced by the core helpers; the CLI keeps a local UTF-8 helper because it links no engine library; the path-string check runs inside `verify_quality.ps1 -Check Format` and scans product code, not tests; it catches path-to-text only, so text-to-path joins (scene sidecar names, shader intermediates, CMake directory macros) were converted to `path_from_utf8` by review; `is_finite` takes any floating-point scalar, glm vectors, quaternions and matrices.
8. **T007 test fakes** can run any time before M43; it is light and touches tests and RHI header comments only. As built: `tests/fake_rhi.hpp` holds `FakeDeviceBase` (the former `NullDevice` no-ops; `NullDevice` is now its empty final form and `null_device.hpp` is gone) and `FakeCommandListBase`; the 3 fake devices and 6 fake command lists derive from them and override only what they observe. `counting_device.hpp` went from 1,152 to 1,092 lines: most of it mirrors backend contracts (validation, slot pools, bind rules) and its 38 observation getters, which stay so the 295 test call sites keep their API. RHI header comments keep ADR references and drop task, spec and milestone history.
9. **T008 convergence.**

## Validation protocols

- V-CPU: `./scripts/dev.ps1 test -Label <modules>`; the full suite where a header with many includers changes (T002, T004, T006).
- V-GOLDEN: `aurore golden compare` locally (all eight cases, zero tolerance) for T001 and at convergence.
- V-LIVE: [live-editor-check](../../../.agents/procedures/live-editor-check.md) on a temp Sandbox copy (T005 save/reload, T006 non-ASCII path).
- V-CI: the per-PR quality gate; the full matrix at convergence.

## Risks

- Scripted renames conflict with any parallel branch: one PR at a time on those files.
- `std::format` and fmt differ in small specifiers across 333 log calls: build clang-asan before merging T006.
- The first save after T005 renames the Sandbox sidecars once (a Git diff in `projects/Sandbox`).

## T003 measurements

Windows x64, clang-release (Clang 22.1.8, /O2), Catch2 3.7.1. Mean microseconds
per complete scan on the same machine, with no other builds or tests running.
The baseline is 79be159a with the same benchmark added. Setup is outside the
timed region. Every entity has Position, every second has Velocity and every
third has Mass. The view timing includes construction and reading the intersection.

| Scan | 10k before | 10k after | 100k before | 100k after |
|---|---:|---:|---:|---:|
| has Velocity | 156.82 | 20.63 | 1559.34 | 270.39 |
| get Position | 147.90 | 12.33 | 1492.45 | 125.03 |
| View of all three | 196.53 | 9.11 | 1961.98 | 96.03 |

Run `./scripts/dev.ps1 configure -Preset clang-release`, then
`./scripts/dev.ps1 build -Preset clang-release -Target aurore_tests` and
`./build/clang-release/tests/aurore_tests.exe '[!benchmark]' --benchmark-samples 40 --benchmark-resamples 1000`.
Catch2 excludes benchmarks from ordinary test runs. These are local CPU
measurements. They do not predict frame time.

## Human demo

At M42 convergence (T008), on the RX 7900 XTX, Debug:

From the repository root in PowerShell, build Debug and let the launcher copy Sandbox
under a Unicode path. It prints the work directory, log path and editor PID.

```powershell
./scripts/dev.ps1 configure
./scripts/dev.ps1 build
$oldTmp = $env:TMP
try {
    $env:TMP = (New-Item -ItemType Directory -Force -Path (Join-Path $env:TEMP 'aurore-界')).FullName
    ./scripts/dev.ps1 editor -Scene Assets/Scenes/terrain_scene.json -LogLevel debug -FixedStep 0.016 -Detach
} finally {
    $env:TMP = $oldTmp
}
```

1. Select the terrain in Hierarchy. In Inspector, enable Brush Tool under Sculpt and Paint, select Paint and drag a contrasting layer across the terrain.
2. Save and reopen the same scene under the printed work directory's `Sandbox/Assets/Scenes`. The painted area should persist. Painting replaces the hashed `.splat` and removes the old one. The unchanged `.r16` keeps its name.
3. Enter Play, stop and quit. Check `editor.log` in the work directory for debug lines, validation enabled and no errors.
4. Run the [T003 benchmark](#t003-measurements) for the ECS numbers. `ctest --preset msvc-debug -R layering` checks that `ecs`, `world`, `procedural`, `scene_io` and `simulation` link no RHI.
