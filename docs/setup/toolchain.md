# Windows Development Toolchain (Aurore)

This is the reference for the Windows development and GitHub-hosted CI
installation. Protocol amendment: 2026-10-06. The gates below are executable
requirements, not a claim that newly added checks have already passed.
The Apple Silicon toolchain and its probe are in [macos.md](macos.md).

| Tool | Required minimum / installation | Purpose |
|---|---|---|
| Windows | 11, x64 | Primary target (ADR-0001) |
| Visual Studio | 2026, Desktop development with C++ workload; 18.6+ recommended | MSVC, Windows SDK, x64 developer environment |
| MSVC | Toolset 14.51+ (compiler 19.51+) | C++23 `/std:c++23preview`; project `/W4 /WX` |
| LLVM | clang-cl, clang-format and clang-tidy 20.1.8+, identical versions from one full LLVM installation | Secondary compiler, formatting and analysis |
| CMake | 3.28+ | Repository CMake/preset requirements |
| Ninja | 1.11+ | Generator used by every preset |
| sccache | 0.20.1+, `winget install --id Mozilla.sccache --scope machine`, then grant the runner services read access (below) | Compiler cache: required by CI (ADR-0002 2026-12-03), optional locally via `-DCMAKE_CXX_COMPILER_LAUNCHER=sccache` |
| Git | 2.40+ | Repository maintenance baseline |
| vcpkg | Bootstrapped checkout; dependencies pinned by `vcpkg.json` builtin-baseline | `VCPKG_ROOT`; CI bootstrap commit is pinned in `ci.yml` |
| Vulkan SDK | LunarG 1.4.357.0+ (headers 1.4.357+) | x64 loader library, headers, validation layers, SDK tools |
| slangc | 2026.13.1+; bundled in the above SDK | Build-time Slang -> SPIR-V compilation (ADR-0007) |
| PowerShell | 7.2+ (`pwsh`); use a currently supported release | Native stderr redirection semantics required by probes and CI |
| Catch2 | 3.7.1, pinned in `tests/CMakeLists.txt` | Fetched by CMake; no separate installation |
| RenderDoc | Recommended, optional for toolchain diagnosis | Manual frame captures when required by a feature |
| GPU/vendor driver | Working Vulkan ICD for loader/device diagnosis; real GPU for interactive rendering evidence | Use current vendor driver; WMI inventory is not Vulkan validation |
| Tracy / vendor profiling tools | Optional until a feature needs them | Profiling; not an existing CI regression gate |

A machine-scope winget install keeps the sccache package folder readable only
by the installing user, administrators and SYSTEM, so the `NETWORK SERVICE`
runner services cannot start `sccache.exe` through the
`C:\Program Files\WinGet\Links` symlink (CI run 47121377145: "sccache.exe
failed to run"). From an elevated shell, grant `BUILTIN\Users` read/execute,
as for the rest of Program Files:

```powershell
icacls "C:\Program Files\WinGet\Packages\Mozilla.sccache_Microsoft.Winget.Source_8wekyb3d8bbwe" /grant "*S-1-5-32-545:(OI)(CI)RX" /T
```

Use the [Windows setup instructions](windows.md) for installation. LLVM must
include its `compiler-rt` x64 sanitizer libraries, not just clang-cl.exe.
Standalone LLVM 22.1.8 was inspected on 2026-10-06 and contains the ASan DLL/
import library/thunks and UBSan standalone/C++ libraries; this is installation
research, not an executed sanitizer pass. Python and Node.js are not required
by these quality gates.

## Required environment

- `VCPKG_ROOT`: chosen bootstrapped checkout, reselected after VS initialization
  if it replaced the value with Visual Studio's bundled vcpkg. CI explicitly
  preserves the action's pinned checkout rather than selecting that bundled copy.
- `VULKAN_SDK`: installed LunarG SDK; recent releases may name the diagnostic
  tool `vulkaninfoSDK.exe` rather than `vulkaninfo.exe`.
- An **x64 Visual Studio developer shell**, including `cl`, `INCLUDE`, `LIB`,
  `WindowsSdkDir` and `VSCMD_ARG_TGT_ARCH=x64`. Ninja and clang-tidy do not
  replace the MSVC/Windows SDK environment.
- LLVM tools on PATH, with identical reported versions and executable directories
  from the same full installation used for the analysis/sanitizer builds. Select
  it **after** initializing the VS shell; see [windows.md](windows.md).

```powershell
./scripts/verify_environment.ps1
```

All mandatory checks must pass: missing/old tools, native nonzero statuses,
unreadable versions, mixed LLVM versions/install origins, or incomplete SDKs
exit 1. Each tool is resolved to the first application in PATH order; its exact
version and executable path are reported, and the three LLVM tools must match.
The script checks SDK installation and runs `vulkaninfo(SDK) --summary`, retaining
the reported loader/device information. This needs a functioning Vulkan ICD;
it does **not** establish renderer-required device capabilities, clean validation
layers during rendering, a rendered frame, or editor save/reload. Help output
is not a health probe (some Vulkan SDK tools legitimately exit 1 for `--help`);
no native nonzero status is ignored. Optional GPU inventory and RenderDoc
presence are explicitly INFO/WARN, never runtime proof.

PowerShell 7.0/7.1 can treat redirected informational native stderr as a
terminating PowerShell error under `ErrorActionPreference=Stop`, even when
the executable exits zero. The scripts require 7.2+, where redirected native
stderr no longer inherits that preference; native exit codes are checked
explicitly. This is a compatibility correction, not permission to ignore
nonzero exits. See [Microsoft's native-error semantics](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.core/about/about_preference_variables#%24erroractionpreference).

## Reproducible editor frames

From the repository root with an msvc-debug build and a Vulkan GPU, this command
opens a temporary Sandbox copy. The view starts lit.

```powershell
./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json -FixedStep 0 -RenderSize 960x540
```

The fog drift and grass wind stay frozen. Omit `-FixedStep` for wall time or
use `-FixedStep 0.015625` to advance by 1/64 s per non-minimized frame.
The editor accepts `--fixed-step` in seconds from 0 to 0.25 inclusive. The
first frame starts at zero. Play uses this delta for its 60 Hz simulation.
Pause and manual stepping still work. Temporal sampling and GPU history can
change pixels even when scene time is frozen.

`--render-size WIDTHxHEIGHT` sets each dimension to 1–4096 pixels independently
of the panel. Resize the panel to see the image fit without stretching.
Without this option the target follows the panel. Both options work separately.

`--transient-memory <mode>` debugs the memory of the frame graph's temporary
images and buffers: `aliased` (default), `pooled` (nothing is shared) or
`clobbered` (filled with NaNs before each first use, so a pass that reads stale
contents shows it). `aurore golden compare` takes it too, and
`aurore run editor.frame` reports the bytes of the last frame.

`--async-compute off` keeps every pass on the graphics queue. By default the
passes marked `AsyncCompute` (sky view and aerial perspective) run beside the
shadow cascades on the GPU's second queue, when it has one.
`aurore golden compare` takes the switch too.

## GPU pass timings

From the repository root with an msvc-debug build and a Vulkan GPU, run

```powershell
./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json -RenderSize 960x540
```

Select **Renderer**. The upper right lists recorded passes in milliseconds,
including individual shadow cascades, fog injection and integration. Enlarge
the view if the table is clipped. Cached lookups appear only when rebuilt.
Preview passes are excluded. The overlay leaves the captured PNG unchanged.

The table uses the last completed submission. A busy GPU can delay updates.
An unsupported timestamp reads `n/a`. Pass intervals can overlap, so adding
the rows does not give frame time; the **GPU frame** row does. Values from a Debug build or an instrumented
session are diagnostic only.

To inspect the same labels, launch the editor under RenderDoc on a temporary
Sandbox copy, select Renderer and press F12. Open the capture's Event Browser.
Keep validation on. If RenderDoc's overlay triggers presentation errors,
check the loader order and put Khronos validation before the capture layer
for that process. See the [validation notes](../../.specify/specs/0042-editor-automation/research.md#t005c-gpu-pass-timings).

## Scenario replay

Run `aurore scenario run <file> --out <dir>` for a hidden, fixed-step editor session. See the [scenario format and PowerShell demo](../../tools/aurore_cli/README.md).

## Golden images

Install Git LFS and run `git lfs pull` after cloning. The editor tests verify the 1080p reference headers. Run `aurore golden compare` at the repository root with a Vulkan GPU for the full [visual checks and failure demo](../../tools/aurore_cli/README.md#golden-images). Use `aurore golden compare --scene grass` for one case. Follow [local visual validation](../../.agents/procedures/live-editor-check.md) for coverage and evidence. Only explicitly requested `golden update` runs replace references.

## Editor CLI

The Windows editor build includes the `aurore` target. Run this demo from the repository root in PowerShell 7.3+ with a Vulkan GPU. It uses a fresh temporary copy of Sandbox. Each call writes one compact JSON line. Expect a new GUID, the camera framed on the selection, and one simulation tick while paused.

```powershell
./scripts/dev.ps1 configure
./scripts/dev.ps1 build
$session = ./scripts/dev.ps1 editor -Detach
$editorId = ($session | Where-Object { $_ -like 'pid=*' }) -replace '^pid='
$cli = './build/msvc-debug/tools/aurore_cli/aurore.exe'
& $cli --pid $editorId scene new
$created = & $cli --pid $editorId entity create | ConvertFrom-Json
$created.result.data.guid
& $cli --pid $editorId camera frame
& $cli --pid $editorId play start
& $cli --pid $editorId play pause
& $cli --pid $editorId play step
& $cli --pid $editorId play stop
& $cli --pid $editorId capture (Join-Path $env:TEMP "aurore-$editorId.png")
& $cli --pid $editorId run file.quit '{"discard":true}'
```

On macOS the same commands reach the editor through a local socket: see [macos.md](macos.md#local-automation).

Use `aurore [--pid PID] COMMAND`. Without a PID exactly one `aurore_editor.exe` must be running. Enable the [local pipe](../../.specify/specs/0042-editor-automation/plan.md#local-pipe) in the editor (the default). Connection timeout is 3 seconds, each exchange allows 15 seconds. After a timeout check the scene before retrying an edit. A command may have run even if its reply was lost.

| Command | Behavior |
|---|---|
| `scene new`, `scene load PATH`, `scene save [PATH]` | Replace the active scene, open a scene or save to the given or current file. Explicit paths resolve from the client working directory. |
| `entity query`, `entity get GUID` | List GUIDs, labels and selection, or read the serialized components. GUIDs are 16 lowercase hex digits. |
| `entity create [TYPE]`, `entity delete GUID` | Create and select `empty` (default), `directional_light`, `point_light`, `spot_light`, `terrain` or `vegetation`. Creation returns `result.data.guid`. Deletion promotes children and supports undo. |
| `entity set GUID COMPONENT JSON` | Edit one component, e.g. `entity set $guid Light '{"color":[1,0.5,0.25]}'` or `entity set $guid Name '"Sun"'`. |
| `camera frame [GUID]`, `camera set JSON` | Frame the selected entity or select and frame a GUID. Update orbit fields with e.g. `camera set '{"target":[0,1,0],"distance":6,"yaw":0,"pitch":0.3}'`. Distance 0.5–1000, angles in radians, pitch −1.5 to 1.5. Changes appear next frame. |
| `run animation.preview JSON` | Show a clip of a skinned model until the selection changes, e.g. `run animation.preview '{"guid":"…","clip":"Walk_Loop","time":0.4}'`. Without `time` it plays; an empty `clip` ends it. An unknown name returns the model's clips. |
| `play start`, `play pause`, `play step`, `play stop` | Start or resume, pause, advance one paused tick, or restore the authored scene. |
| `capture [PATH]` | Save the rendered view to a new PNG (default `capture.png` in the client's working directory). The reply includes `result.data.path`, `width` and `height`. |
| `capture --window [PATH]` | Save the whole editor window, with every panel, in display pixels (default `window.png`). |
| `logs` | Read the last 256 lines. Continue with `run editor.logs '{"after":123,"limit":32}'` using the previous `result.data.cursor`. |
| `run editor.frame` | Read `result.data.frames_in_flight`, `capabilities` and `memory_budget` alongside the frame number. Usage and budget are device-local bytes. When `capabilities.memory_budget` is false, VMA estimates both. Bindless limits are hardware ceilings per descriptor type, independent of the current table size. |
| `wait-frames N` | Wait for at least N frame advances (1–1000000) from an initial probe. Print only the final reply. |
| `run NAME [JSON]` | Invoke a registry command with named arguments. Discover schemas with `run commands.list`. File commands need a `path`: no dialog opens for automation. With unsaved changes `file.quit`, `file.new_scene` and `file.load_scene` are refused: save first, or pass `"discard":true`. |

Check `$LASTEXITCODE` after each call. 0 means success, 1 means an editor error, refusal or cancellation, 2 means invalid CLI arguments and 3 means connection or protocol failure. Editor replies include `frame` and either `result` (status, message and data) or `error` (code and message). Local errors have a null ID and no frame.

### Viewport capture

Select Viewport or Renderer and keep the editor visible. Use a new `.png` name
in an existing directory. The editor refuses to overwrite a file. For example,
launch the [fixed-size demo](#reproducible-editor-frames) and run this from a
second PowerShell at the repository root with only that editor open.

```powershell
./build/msvc-debug/tools/aurore_cli/aurore.exe capture ./view.png
```

Expect a 960×540 sRGB image of the rendered scene before panel scaling and
ImGui overlays. Capture waits for frame submission, GPU readback and PNG
encoding, so it can pause the editor. A skipped frame or missing view fails
the request. The raw RGBA8 limit is 64 MiB.

## Editor MCP bridge

Build the [editor CLI](#editor-cli). From the repository root, start a temporary Sandbox with `./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach`. Keep the editor open while connecting. A Vulkan GPU is required.

Claude Code can load the project [`.mcp.json`](../../.mcp.json) after you review and approve the server. That file names the Windows build; [a Mac needs its own entry](macos.md). For other MCP clients, configure a local stdio server named `aurore` with the absolute path to `build/msvc-debug/tools/aurore_cli/aurore.exe` and arguments `["mcp"]`. With several editors, use `["--pid", "1234", "mcp"]` with the PID printed at startup. The bridge stays bound to its first editor PID. Reconnect after restarting the editor. You can build while the server runs: the build moves the running file to `aurore.in-use-<stamp>.exe`, and a later link deletes it once the server has stopped. The server keeps the old code until the client reconnects.

Ask the agent to list the Aurore tools, call `create_empty_entity`, pass its `result.data.guid` to `camera_frame` as `guid`, then call `entity_get` for that GUID. Expect a new selected entity in the hierarchy, the orbit camera centered on it and a Transform in the reply. Close the temporary session when done. The server exposes the editor's registry, including commands that edit or save the active scene. Review tool requests accordingly.

- The bridge negotiates [MCP initialization](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle) for 2025-11-25 or 2025-06-18. It reads one UTF-8 JSON object per line (1 MiB maximum, depth 64) and writes only [stdio protocol messages](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports). EOF ends the session.
- [Tool discovery and calls](https://modelcontextprotocol.io/specification/2025-11-25/server/tools) use the editor's argument schemas. Dots become underscores, so `entity.get` becomes `entity_get`. Tool text contains the editor reply including its frame. Execution failures set `isError`. Calls run serially. The additional `wait_frames` tool takes an integer `count` and stops issuing probes after 15 seconds. An in-flight exchange can take another 15 seconds.
- Call `capture_view` (the 3D view) or `editor_capture` (the whole window) without arguments. The bridge supplies a private temporary path, returns the PNG as base64 MCP image content (up to 32 MiB before base64 encoding), then removes its temporary file. Use the CLI to keep a local file.

## Exact quality commands

Run applicable commands from the repository root in the x64 developer shell, or
through `scripts/dev.ps1` (configure, build, test, format, tidy, editor), which
enters that environment and sets `VCPKG_ROOT` itself (ADR-0041).
This is the command catalog, not a requirement to run every configuration
locally on every task. Preserve diagnostics and actual command exit statuses
in the owning task's evidence. All presets explicitly enable tests, samples,
benchmarks and the editor, and CTest fails when no tests are discovered.

Human-approved2026-10-14 local policy (0017:T007): routine source work uses
one relevant Debug configure/build (normally msvc-debug), affected behavioral
tests and an actual changed-path smoke. Use an existing CTest `-R` selector
or a module label (`ctest --preset msvc-debug -L <module>`, below) when it covers
the affected behavior; otherwise run that preset's suite.

**Module labels (0040:T003).** Every CTest test carries the engine modules its
source file includes directly (`<aurore/<module>/...>`), plus `editor` for
`../editor` headers (`core` when it includes none). `ctest --preset msvc-debug
--print-labels` lists them; `-L rhi` runs that slice, `-LE editor` everything
outside the editor. A test with several labels runs under each of them. The
labels are applied at ctest time from Catch2's filename tags (`-#`) by a
generated `<target>_labels.cmake`, so a new test file needs no label wiring.

**Case inventory (0047:T002).** Run the following from the repository root
after building. Compare like configurations because Debug enables watcher tests.

```powershell
./scripts/test_inventory.ps1 | Export-Csv build/cases.csv
./scripts/test_inventory.ps1 -Compare build/cases.csv | Group-Object Kind,Target
```

The [inventory](../../scripts/test_inventory.ps1) records each CTest name, module
labels and target. Hidden cases carry their Catch tags. Listing a generator
does not run it. [compare_inventories.ps1](../../scripts/compare_inventories.ps1) checks the lists of
Windows and macOS against each other ([macos.md](macos.md#cases-of-each-host)). CTest remains the aggregate for Windows. The executable split
lets CPU tests link without Vulkan, VMA, GameInput or native windows.

| Target | Coverage |
|---|---|
| `aurore_cpu_tests` | Portable engine, editor and CLI logic. Hidden scene generators and ECS benchmark. |
| `aurore_asset_tests` | Asset database independent of the RHI. |
| `aurore_shader_tests` | Host process layer, compiler, GPU layouts, shader ports, Metal probe and Debug watcher, on Windows and macOS. On macOS also the Metal libraries. |
| `aurore_gpu_tests` | The GPU conformance suite: hidden `[gpu]` cases over the public RHI, the same on every backend. Shaders compile for the device's format, and results come back through the public readbacks. It compares buffers on the GPU ([gpu_bench.hpp](../../tests/gpu_bench.hpp)). |
| `aurore_ui_tests` | The editor's ImGui renderer on a fake device, its widgets and the Inspector under a simulated pointer, with one hidden `[gpu]` case on the device of the host. |
| `aurore_tests` | What only the private classes of the host's graphics backend show, with hidden `[gpu]` cases. Also the Windows pipe, and on macOS a hidden `[gui]` window session. |
| `cmake` | Layering, including a negative link fixture. |

CTest skips the hidden GPU cases. Run them on a Mac as [macos.md](macos.md#metal-backend) says, and on a Windows PC with validation:

```powershell
foreach ($suite in 'aurore_gpu_tests', 'aurore_tests', 'aurore_ui_tests') {
    & "./build/msvc-debug/tests/$suite.exe" "[gpu]"
    if ($LASTEXITCODE) { throw "$suite failed" }
}
```

Validation messages of every backend have the log category `GpuValidation` (`rhi::kValidationLogCategory`).

Expand local compiler/Release/sanitizer/analysis checks for affected configuration,
memory/UB, dependency/build, diagnostic or performance risk, recording why.
Do not routinely duplicate the CI presets/Tidy before final full protected CI.
CI still runs all applicable checks below before merge. Required GPU/UI scenarios,
approvals, explicit task acceptance and feature DoD are unchanged; no omitted
local command is reported as executed. Documentation-only acceptance uses
state/link/contract checks; changed instructions still trigger full protected CI.

### Compiler/test matrix

For each of `msvc-debug`, `msvc-release`, `clang-debug`, `clang-release`:

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Replace the preset name consistently for the other three configurations.
Strict compiler warnings apply only to project targets, not fetched/vendor
libraries. A successful build does not execute the editor or GPU demos.

### Formatting

```powershell
./scripts/verify_quality.ps1 -Check Format
```

It first runs [check_path_strings.ps1](../../scripts/check_path_strings.ps1), which rejects
`path.string()` and `generic_string()` in product code (use `core::to_utf8`, ADR-0042 Decision 7).
Every invocation of `clang-format --dry-run --Werror` is checked. Engine,
editor, tools, runtime/game if present, tests, samples and benchmarks are included;
empty input and enumeration errors fail. The script does not rewrite files. The style covers the
Objective-C++ (`.mm`) of the Mac backend. On a Mac, `scripts/dev.sh format` and `tidy` run the same script ([macos.md](macos.md)).

### Static analysis

```powershell
cmake --preset clang-analysis
cmake --build --preset clang-analysis
./scripts/verify_quality.ps1 -Check Tidy -BuildDirectory build/clang-analysis
```

Ninja exports `build/clang-analysis/compile_commands.json`. Building first
provides generated headers/shaders and dependencies. The quality script runs
`clang-tidy -p=<build-directory> <source>` for
each project translation unit, using clang-cl compile commands and the x64
SDK include environment. Translation units run concurrently (`-Jobs`, default
the logical processor count); each file's output is buffered and printed in
sorted file order, and any nonzero exit still fails the check. It excludes fetched third-party translation units,
not project code. Header filtering accepts absolute or relative project paths,
including tools/tests/samples/benchmarks. Each source uses the nearest `.clang-tidy`: the
repository file, and `tests/.clang-tidy` (inherits it) for tests. Since the
2026-12-03 human-approved step A, a short list of checks unsuited to a Vulkan
engine is disabled everywhere and test-fixture noise in tests; both files
record the list and reasons. All other check families still run.
`-ChangedPathsFile <list>` (used by pull-request CI, ADR-0014 2026-12-03)
restricts the run to changed translation units and the units whose Ninja
dependencies include a changed header; configuration changes fall back to a
full run, and an empty selection passes with a message. Without the option the
whole project is analyzed. `-SkipWindowsUnits` keeps only the units that Windows does not
cover: the files of `Get-PathPlatform` for the Mac, and the shared ones with a preprocessor
condition on the platform. The Mac job of a pull request uses it when the Windows jobs also run.
The 2026-10-09 human-approved policy separates **blocking** compiler,
analyzer, correctness and local-copy diagnostics (the explicit
`WarningsAsErrors` list in `.clang-tidy`) from **advisory** generic API,
layout/style suggestions. Advisory output remains in retained reports;
it is not a claim that every recommendation is harmless or resolved.
No blanket autofix, bounds-check overhead, enum ABI rewrite or suppression
is introduced to manufacture success. Revisit findings in the affected
module's scoped review and obtain approval for material API/policy changes.

`.clangd` points code intelligence at the same analysis database, rather
than parsing C++23 as a default older dialect. Configure/build analysis
first and launch the agent/IDE in the required x64 developer environment.

### Debug sanitizers (Windows x64 clang-cl)

ASan and UBSan are separate required jobs, not aliases for ordinary Debug.
For ASan, expose the matching runtime DLL **before building** because Catch2
executes the test binary during post-build discovery:

```powershell
$resource = & clang-cl /clang:-print-resource-dir
if ($LASTEXITCODE -ne 0 -or -not $resource) { throw 'Cannot locate LLVM runtime.' }
$env:PATH = "$resource\lib\windows;$env:PATH"
cmake --preset clang-asan
cmake --build --preset clang-asan
ctest --preset clang-asan --output-on-failure

cmake --preset clang-ubsan
cmake --build --preset clang-ubsan
ctest --preset clang-ubsan --output-on-failure
```

Both presets remain **Debug** (no `NDEBUG`, no optimization), but use `/MD`
and Release-compatible imported C++ libraries: LLVM ASan rejects `/MDd`,
and the installed UBSan C++ runtime has `_ITERATOR_DEBUG_LEVEL=0`. Linking
Debug-CRT/iterator-level-2 libraries is an ABI mismatch, not a warning to
suppress. Ordinary Debug jobs retain their Debug CRT/iterator coverage.
The sanitizer presets map imported Debug configurations to Release (or
configuration-less C ABI/header-only targets), and inherit the matching
vcpkg Release DLL directory on PATH for build-time discovery and CTest.
The job tests and benchmark also stage the mapped enkiTS and meshoptimizer DLLs after
vcpkg app-local deployment. Both variants use the same filename, and a local
Debug CRT DLL would take precedence over the Release directory on PATH.
Call `aurore_stage_jobs_runtime` for new executables that use the pool or `aurore_assets`.
Catch2 is built locally with the same `/MD` runtime and is also instrumented
in the ASan preset so STL container annotations agree across linked objects.
No annotations or ABI-mismatch checks are disabled. `/RTC1` is not used in
these separately instrumented Debug builds; ordinary Debug/Release policy
is unchanged.

- ASan compiles project targets with `-fsanitize=address` and frame pointers.
  Since CMake/Ninja invokes the MSVC-style linker directly, CMake adds the
  matching resource library directory, ASan import library, whole-archive
  dynamic-CRT thunk, SEH interceptor, and `/INCREMENTAL:NO` explicitly.
- UBSan compiles with `-fsanitize=undefined -fno-sanitize-recover=undefined`
  and frame pointers. Windows object autolink unconditionally adds a C++
  runtime for C++ input; `/clang:-fno-rtlib-defaultlib` disables that implicit
  selection and CMake explicitly links the complete standalone runtime for
  `undefined`. Its excluded `vptr`/CFI checks would require the separate C++
  archive; no configured undefined check is removed. The preset sets
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.
- Configuration fails for missing runtime files, a non-Debug/non-Windows/
  non-x64/non-clang-cl configuration, or an incompatible CRT/import mapping.
  It does not fall back to an unsanitized build or runtime-free trap-only checks.
- LLVM explicitly supports Windows UBSan and clang-cl runtime auto-linking.
  **MSVC cl.exe has no UBSan implementation**; do not apply GCC/Clang flags to
  it or label its ordinary Debug results ASan/UBSan. Windows ASan does not
  provide LeakSanitizer coverage. `undefined` does not include `vptr`, and
  object-size checking is limited without optimization; these are upstream
  sanitizer limits, not repository suppression rules.
- Instrumentation covers project code/consumers and fetched Catch2 in the
  ASan job; prebuilt third-party DLLs are not rebuilt/instrumented here.
  Passing CTest proves exercised paths, not all behavior or GPU validity.
- Static Jolt is the scoped exception to prebuilt dependencies: the human
  approved its vcpkg ASan variant on 2026-10-12 in 0015:T002 after a real
  annotate_string mismatch. Only clang-asan selects the overlay triplet;
  only joltphysics uses the consumer's exact clang-cl compiler, /MD Release
  dependency and ASan flags. Other ports keep standard settings and other
  presets use the standard triplet. Compiler path is passed before vcpkg
  install with ABI tracking; never disable compiler tracking or annotations.
  This does not change the Debug consumer or waive real backend smoke.
- GameInput (vcpkg `gameinput` 3.4.218 at the pinned baseline; ADR-0027,
  0030:T002) is Microsoft's `Microsoft.GameInput` NuGet package: a header
  and a static `gameinput.lib` linked privately by `aurore_platform` for
  gamepads only. Building and the CPU tests need no runtime (the tests use a
  fake gamepad). Running with gamepads needs the GameInput runtime installed
  (`GameInputRedist.msi`, installed by the port under
  `vcpkg_installed/x64-windows/tools`); without it the editor and samples log
  "Gamepad input unavailable" once and run without gamepads.
- When changing LLVM installations, refresh each affected configure preset with
  `cmake --fresh --preset <preset>` and confirm `CMAKE_CXX_COMPILER` in the
  resulting CMake cache names the selected installation before building.
  Use that compiler's resource directory for ASan; do not mix cached compilers
  with runtime DLLs from another LLVM release. CI reads the configured compiler
  from the ASan cache and publishes its runtime directory through `GITHUB_PATH`
  after configure, so it is available before both build discovery and CTest.
  It also re-prepends that exact directory **after vcvars** for build/test:
  the MSVC bin directory contains a different DLL with the same ASan name.
  GITHUB_PATH alone is insufficient once developer-shell initialization
  changes ordering; otherwise Catch2 discovery can exit0xc0000139.

Primary sources: [LLVM clang-cl runtime linking](https://clang.llvm.org/docs/UsersManual.html#finding-clang-runtime-libraries),
[ASan usage/platforms](https://clang.llvm.org/docs/AddressSanitizer.html),
[UBSan checks/platforms](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html),
[MSVC ASan support](https://learn.microsoft.com/en-us/cpp/sanitizers/asan-building).
[LLVM's Windows ASan CRT restriction](https://github.com/google/sanitizers/wiki/AddressSanitizerWindowsPort#debug-crt-incompatibility),
[CMake imported-configuration mapping](https://cmake.org/cmake/help/latest/prop_tgt/MAP_IMPORTED_CONFIG_CONFIG.html).
[MSVC STL annotation consistency](https://learn.microsoft.com/en-us/cpp/sanitizers/error-container-overflow).
[LLVM Windows runtime-defaultlib selection](https://clang.llvm.org/docs/UsersManual.html#finding-clang-runtime-libraries).

The fully instrumented reflection-error compatibility workaround and its
native before/after evidence/revisit condition are recorded in
[TD-0005](../technical-debt.md#td-0005--windows-clang-cl-asan-exception-cleanup-compatibility-workaround).
No exception contract, test or sanitizer/annotation is disabled by it.

## CI installation, trust and retained evidence

CI runs on GitHub-hosted machines ([ADR-0050](../decisions/ADR-0050-hosted-ci-runners.md)).
Visual Studio, CMake and Ninja come from the `windows-2025-vs2026` image.
[`setup-windows`](../../.github/actions/setup-windows/install.ps1) installs LLVM, the
Vulkan SDK, sccache and vcpkg at pinned versions and checks each downloaded file's
SHA-256. When you change a version, change its hash in the same commit.
The Mac jobs run on the `xcode-27` image; [macos.md](macos.md#ci) describes them.
Action SHAs are verified against their official repository tags; token access
is `contents: read`, and checkout does not persist credentials.

The 2026-10-12 human-approved [ADR-0014](../decisions/ADR-0014-ci-task-delivery.md)
policy uses draft PRs for intermediate pushes, then final PR CI on Ready for
review/non-draft changes. There is no duplicate main push run. Since 0040:T003
([ADR-0039](../decisions/ADR-0039-workflow-v2.md) Decision 5) a code/build/
dependency/CI/script/instruction/unknown PR runs msvc-debug, clang-asan and
(since 0047:T004a and T015a) macos-debug and macos-asan build/test, the comparison of the test cases of both hosts,
clang-tidy on the changed translation units (on the Mac, those that Windows does not cover) and formatting on both hosts, and state.
Since 0047:T016, a PR whose files belong to one platform runs the checks of that platform only.
The full matrix (all five Windows CI presets, macos-debug, macos-release, macos-asan, whole-tree clang-tidy, formatting, state)
runs on `main` daily, on manual dispatch and before a milestone converges:

- a `schedule` run starts daily at 02:00 UTC;
- `gh workflow run CI --ref main` (or `--ref <branch>`) starts one by hand.

A failed daily full run blocks the next `/next`, which selects or adds its fix
first (ADR-0039; the `/next` check arrives with 0040:T004).
An explicit non-executable allowlist of documentation, evidence and agent
instructions (`AGENTS.md`, `CLAUDE.md`, `.agents/**/*.md`) runs current mandatory scope/state/fixture checks without compiling
the engine; skipped checks are not claimed as passing tests.
`scripts/ci_change_scope.ps1` names the platforms that a change needs (`none`, `windows`, `mac` or `both`), from a short
list of files that only one host compiles. `ci.yml` starts the jobs of those platforms, and `scripts/ci_quality_gate.ps1`
requires them and rejects any other result. Everything else needs both: shared code, build rules, scripts, CI, policy and
unknown files. The daily full run checks both hosts whatever changed, and is the only one that compares the test cases
after a PR of one platform. A new file that only one host compiles is added to `Get-PathPlatform` (`scripts/path_platform.ps1`), with a sample in
`scripts/test_ci_change_scope.ps1`.

Main's required Actions-app `quality-gate` must actually execute and require
every applicable dependency; failed/missing/cancelled applicable results
block merging. The decision is `scripts/ci_quality_gate.ps1`; its fixtures,
`scripts/test_ci_quality_gate.ps1`, run in the state job. A new job must be added to
the gate's `needs` and to that script. Migrate from the historical nine unconditional required
contexts only after the actual new full gate passes; strict freshness and
no bypass remain. The state job uses `-CheckTracked` without `-RequireReady`:
consistent blocked/approval checkpoints are valid, not permission to proceed.
All actions stay SHA-pinned and the token contents:read. New PR runs cancel
superseded runs, including conversion back to draft; draft jobs do not run
on any machine. Each job uses all the cores of its own machine, and restores the
vcpkg and sccache directories from `actions/cache`. Four `clang-tidy` jobs share the
files; on a pull request they skip a unit that already passed with the same inputs
(`-ResultCacheDirectory`, `-Shard` in `scripts/verify_quality.ps1`). The inputs include the headers that Ninja recorded, so
these jobs set `SCCACHE_DIRECT=false`: in its default direct mode sccache loses them on Windows
([KI-0028](../known-issues.md#ki-0028--sccache-loses-the-headers-of-a-cached-windows-compile)). Set it too for a local build with sccache.
A change without C++, build or analysis files skips the toolchain and the build of these jobs (`-Preflight`).
The repository has 10 GB of caches, and GitHub removes the least recently used ones above that. `scripts/deliver.ps1`
therefore deletes those of a merged PR and of its branch, and keeps one set for an open PR
([ADR-0050](../decisions/ADR-0050-hosted-ci-runners.md)). A slow run whose log says `Cache not found` has met this limit;
`gh cache list --sort size_in_bytes` shows what takes the space.
Timeouts are 10 minutes for state, 15 for formatting, 60 for the Mac and 180 for the Windows build/analysis;
new scope/gate jobs have their bounded workflow timeouts. Actual deployment/
overlap and protected publication evidence belong to 0017, not this policy.

Configure/build/test/analysis/format/state transcripts and JUnit reports where
applicable remain `evidence-*` Actions artifacts for **14 days**. They are scratch
transport, not durable acceptance storage: durable acceptance is the task ledger
(commands, results, pointers) plus, where raw artifacts cannot be regenerated,
a committed `validation-evidence-*.zip` in the feature directory. Under
[ADR-0015](../decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15
amendment) no evidence release is published; earlier `evidence-*` releases are
historical and not re-verified.

<a id="one-pr-evidence-release-lifecycle"></a>
### One-PR delivery record

Before final CI, put code/contracts and local acceptance evidence in the one
owned draft PR and record its actual number/URL in the task ledger with a truthful
`[v]` snapshot (never future CI, merge, cleanup or `[x]`). Observe the remote final
head (`gh pr view <n> --json headRefOid,isDraft` equals the reviewed local HEAD and
is still draft) before marking Ready; any changed source head needs fresh
applicable CI and review.

After the current-head run succeeds, merge natively with the maintainer `gh`
credentials (runner permissions stay `contents: read`):

```powershell
gh pr merge <n> --merge --match-head-commit <reviewed head> --delete-branch
git status --short --branch   # clean main, fast-forwarded to the merge
git branch --list <branch>    # empty
git ls-remote --heads origin refs/heads/<branch>   # empty
```

Nothing else is published. Protected main requires the fail-closed `quality-gate`
on the exact head, so MERGED implies the applicable full/documentary gate passed.
Documentation scope runs state/scope/gate with engine/analysis/format explicitly
skipped (not passing tests); full scope on a PR runs msvc-debug and clang-asan, changed-file Tidy, Format and gate;
scheduled and manual runs add msvc-release, clang-release, clang-ubsan and whole-tree
Tidy (`clang-debug` is local-only since the ADR-0014 2026-12-03 amendment).

**Recovery and delivery record.** The next `/next` verifies the predecessor with:

```powershell
gh pr view <n> --json state,headRefOid,mergeCommit   # MERGED; merge commit's 2nd parent == headRefOid
gh run list --commit <reviewed head> --event pull_request --json databaseId,workflowName,conclusion
git ls-remote --heads origin refs/heads/<branch>; git branch --list <branch>   # both empty
```

then folds `[x]` and one Publication line (PR number, reviewed head, merge commit,
CI run id/conclusion) plus rollups/checkpoint into the **next ordinary task's
branch/PR**; no receipt, closure or recovery-bookkeeping PR, no direct main commit
and no rerun of prior implementation. A `[v]` task whose PR is not MERGED stays in
publication and the same invocation resumes Ready/CI/merge. The state checker
remains offline; network recovery belongs to `/next`. Today's main may legitimately
be later than the merge commit.

The merge record cannot replace local acceptance, human/GPU approval or the
committed contracts, and successful CI does not establish GPU/performance acceptance.

## Performance baseline execution

The benchmark executable is under `benchmarks/`, not `tests/`. After a Release
build, run from the repository root:

```powershell
./build/msvc-release/benchmarks/aurore_bench_job_system.exe
```

The executable checks the parallel sum and prints timings. For a baseline, run
seven fresh processes per revision on the same idle machine. Record the samples
and medians in `docs/performance/job-system-baseline.json` with date, CPU,
compiler, preset, source revisions, command and workload. Preserve both sides
of the comparison. The Mac results are in
`docs/performance/macos-cpu-baseline.json`. CI does not update the baseline or gate on one timing.
RenderDoc captures and interactive
GPU/performance evidence require the approved feature-specific procedure.
