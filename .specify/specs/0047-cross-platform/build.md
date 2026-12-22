# M46 research — native arm64 build and CPU coverage

Planning snapshot 2026-12-21, Windows checkout `1ff8b9a`. No Mac execution.
Paths below are relative to the repository root. These are proposed choices.

## Evidence and constraints

- [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) targets the M2 Pro, 16 GB, latest public macOS. Adding that target needs explicit amendment of constitution §3 and [ADR-0001](../../../docs/decisions/ADR-0001-cpp-standard-and-platform.md). Keep Windows 11 primary and C++23, CMake, Ninja, vcpkg and Jolt.
- [Apple's C++ table](https://developer.apple.com/xcode/cpp/) lists Xcode 15 for `std::expected`, 15.3 for its monadic operations and `std::format`. Floating-point char conversion requires at least macOS 13.3. These are individual requirements, not proof of full project support. Match the [Xcode host requirements](https://developer.apple.com/xcode/system-requirements) and probe compiler, SDK and runtime together.
- A textual count across engine, editor and tests (.cpp and .hpp) found 120 `std::expected`, 50 `std::format`, five `std::from_chars` and one `std::jthread` occurrence. See `editor/editor_args.cpp` for floating-point parsing and `tests/test_metal_probe.cpp` for worker lifetime. Probe the actual operations, including float input and a joined worker, on the pinned image.
- Both manifests pin [vcpkg b81cab7](https://github.com/microsoft/vcpkg/tree/b81cab76a175645e047601da8f982ad86bff1cc3). Local inspection of that exact checkout found the static Darwin [arm64-osx triplet](https://github.com/microsoft/vcpkg/blob/b81cab76a175645e047601da8f982ad86bff1cc3/triplets/arm64-osx.cmake), enkiTS 1.12, Jolt 5.6.0, SDL3 3.4.12 and ImGui 1.92.8. The GameInput 3.4.218 port requires Windows. Presence of a port does not establish that it builds.
- [Manifest platform expressions](https://learn.microsoft.com/en-us/vcpkg/reference/vcpkg-json) can restrict dependencies by target. The current [manifest](../../../vcpkg.json) unconditionally installs GameInput, Vulkan, VMA and Win32/Vulkan ImGui bindings. Preserve the tinygltf overlay, common ImGui configuration and Windows feature set. Inspect transitive defaults after resolution.
- `CMakeLists.txt:62–80,132–173` restricts sanitizer builds to clang-cl and includes shader tooling before subdirectories. `engine/CMakeLists.txt` aggregates all modules. `engine/platform/CMakeLists.txt` requires GameInput and Win32 libraries. `engine/rhi/CMakeLists.txt` links Vulkan publicly. Turning off samples and editor is insufficient.
- [Slang](https://shader-slang.org/tools/) distributes Apple Silicon tools. `cmake/AuroreShaders.cmake:35–45` searches for slangc and `engine/gpu_layouts/CMakeLists.txt` generates C++ layouts through reflection. Check availability and digest for the selected release meeting the repository floor (2026.13.1 per `docs/setup/toolchain.md`). Do not assume a Vulkan SDK or duplicate generated layouts.
- `engine/shader_system/src/shader_compiler.cpp` and `hot_reload_watcher.cpp` include Windows headers. Separate host process execution and file notifications from reflection/cache logic. The Debug watcher needs a tested native implementation or an explicitly recorded host boundary. `engine/core/src/{fs,utf8}.cpp` already contain non-Windows paths. Exercise failed atomic replacement, Unicode and case-sensitive paths.
- `tests/CMakeLists.txt:182–249` links the main executable to VMA, editor core and layout generation even for CPU work. The separate asset test target shows the smaller dependency boundary. Retain the layering check and per-source Catch discovery labels. A CTest label cannot remove a link dependency.

## Decisions for the batch

- **Compiler and support.** Recommend native arm64 AppleClang/libc++ from a stable, explicitly recorded Xcode on the target macOS. This minimizes ABI and SDK variations. Upstream LLVM plus a separately managed runtime gives newer library features but requires ABI-compatible dependencies and another deployment toolchain. Do not promise Intel or older OS support without testing.
- **Coverage.** Recommend a shared portable CPU suite including renderer planning, fake RHI, shader tools, asset, simulation and editor logic. Keep real Vulkan and Windows integration checks on Windows. A smaller logic-only bootstrap gets earlier feedback but leaves renderer contracts unchecked and is insufficient for final cross-platform parity. A Vulkan compatibility layer would add SDK and driver dependencies outside the approved native Metal direction.

## Candidate implementation slices

1. **Heavy, dependency and compiler probe.** Read manifests, `CMakePresets.json`, `docs/setup/toolchain.md` and Apple table. Resolve arm64 host and target, compile/link/run representative features plus Jolt and enkiTS, record versions, flags and peak parallelism on 16 GB. Require repeatable clean and cached installs, unchanged x64 Windows resolution and actionable errors on missing prerequisites.
2. **Heavy, target separation after probe.** Read root/engine/test CMake files and `tests/layering.cmake`. Isolate backend sources and hidden GPU fixtures, preserve neutral APIs. Validate clean Ninja Debug and Release builds on Mac without Win32, Vulkan, VMA or GameInput and unchanged Windows builds and discovery.
3. **Heavy, host tools after probe.** Read GPU layout generation, shader compiler and watcher. Compare layout records and test compilation, diagnostics, invalidation and paths containing spaces on both hosts. Verify native binaries. Exercise edits in the Windows editor with clean validation logs if shared hot reload changes.
4. **Heavy, test parity after 2–3.** Inventory cases by name, module and host. Require discovered and passing portable cases on arm64 including real Jolt and independent assets. Report every platform-specific exclusion with reason and alternate host coverage. Fail on missing or zero tests. Keep all Windows GPU, editor and sanitizer checks. A Mac CPU run establishes no Metal rendering claim.

Unverified here: actual installed Xcode, binary availability of the matching Slang revision, arm64 port compilation, sanitizer compatibility, peak memory, case parity and timings. Resolve these before declaring the Mac build supported.

## Findings for T004 (2026-12-22)

A temporary build of core, ECS, physics, world, input, simulation, procedural and scene I/O with AppleClang
ran 109 test cases on the M2 Pro. 108 passed, with Jolt 5.6.0 and with 5.7.0. It was not a repository preset,
so it is not T004 evidence. It raised two points, settled in T004:

- The vcpkg Jolt library has no RTTI on macOS, so `JoltJobs` failed to link: "typeinfo for
  JPH::JobSystemWithBarrier" was undefined. `vcpkg.json` turns on the port's `rtti` feature on macOS only.
  Compiling `jolt_jobs.cpp` with `-fno-rtti` also links, but libc++ gives `std::function` another virtual table
  without RTTI, so one library would mix two layouts.
- `tests/test_character_system.cpp` turned by -12 degrees instead of 12 at an exact half-turn. Apple's
  `atan2f(-0, -1)` returns -pi one unit in the last place short (-0x1.921fb4p+1), so the wrap into (-pi, pi] missed it.
  `character_facing` now takes a turn within 1e-6 rad of a half-turn as one, which keeps the rule of ADR-0031.

## Boundary after T004

On macOS the root `CMakeLists.txt` sets `AURORE_CORE_ONLY`: `aurore_engine_core` (core, assets, ECS, world,
procedural, scene I/O, physics, input, simulation and the common part of platform), its 46 test files and the benchmarks.
Windows builds the same target inside `aurore_engine_cpu`. In `tests/CMakeLists.txt` a new test file goes
in the first list when it includes no renderer, RHI, editor or tool header.

For T015: a trial with the switch off and slangc on PATH compiled the other CPU test files with AppleClang. One
source failed, `editor/automation_rpc.cpp`: this libc++ has no `<spanstream>`. Nothing was linked or run.

## Boundary after T006 (2026-12-22)

The switch is now `AURORE_ENGINE_ONLY`: macOS builds every engine module, the SPIR-V shaders, the generated GPU layouts and
`aurore_shader_tools`. Only the editor logic, the CLI and the test files that need them or the renderer wait for T015.

- `engine/shader_system/src/host_process.hpp` starts a tool from an argument list. Windows quotes the list for `CreateProcessW`;
  macOS uses `posix_spawn`, with a process group so that a stop also ends what the tool started.
- `directory_watcher.hpp` only tells that something changed, from `ReadDirectoryChangesW` or FSEvents. The hot reload watcher
  then compares the saved time of its files, and reads one only 50 ms after its save. Merged or renamed notifications give
  the same result. Reading a file on every notification made Windows refuse an editor's save by rename (CI run 51033891827).
- Destroying the watcher ends a running slangc. It used to wait for it.
- No application has used `HotReloadWatcher` since M42 removed the samples that did, so only its tests exercise it.

## Boundary after T014 (2026-12-22)

macOS also builds the CLI, `aurore_automation` (commands and JSON-RPC, no engine) and `aurore_editor_pipe`. `AURORE_ENGINE_ONLY` still
leaves out the rest of `editor/` and the second list of `aurore_cpu_tests`, including the CLI parsing, MCP and JSON-RPC cases, for T015.
`automation_rpc.cpp` no longer needs `<spanstream>`. `aurore_automation_tests` runs the real tool against a fixture process on both
hosts; its socket cases are Mac only, as `test_automation_pipe.cpp` is Windows only.

## Boundary after T015 (2026-12-22)

`AURORE_ENGINE_ONLY` is gone. macOS builds everything except the Vulkan backend, the editor application, the Windows samples and the
Windows endpoint. `aurore_editor_ui` no longer needs `AURORE_BUILD_EDITOR`, so its tests and its two shaders are in every test build.
The tests that had never run on arm64 showed two differences between the hosts:

- AppleClang fuses `a * b + c` on arm64. The vegetation scene then differed from the committed one, and four of its plants
  stood off the ground. The project now compiles with `-ffp-contract=off` on macOS. Cost on an M2 Pro, Release: about 1% on
  terrain generation (1025 x 1025 samples, 68.6 to 69.5 ms), nothing measurable on `aurore_bench_physics_forest`. This makes the tested scenes equal
  on both hosts. It does not promise equal results from the math library or from Jolt, which is built with its own options.
- `ThumbnailCache::invalidate` queued the previews of an asset in the order of an `unordered_map`, which each standard library
  chooses. They now keep their previous order.
