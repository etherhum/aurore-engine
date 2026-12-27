# macOS setup (Apple Silicon)

macOS is the secondary development and portable CPU test platform ([ADR-0047](../decisions/ADR-0047-cross-platform-foundations.md)).
Windows stays primary: [windows.md](windows.md). This page covers the toolchain, its probe and the
build of the engine modules, the [editor](#editor), the shader tools, the CLI and the [samples](#samples). The Metal backend implements the whole RHI and passes the GPU conformance suite (M47).
Since M48 the editor, scenarios, golden images and samples run on the Mac too. Its [frame times](../performance/mac-frame-times.md) are recorded: the nine golden scenes without clouds or particles hold 120 frames per second.

## Requirements

| Tool | Version | Source |
|---|---|---|
| Mac | Apple Silicon. Rosetta and Intel Macs are refused | |
| macOS | The current public release, 26.0 or later: libc++ provides the floating-point `std::from_chars` the engine uses from 26.0 | Software Update |
| Xcode | A stable release with the macOS 26 SDK or later (AppleClang, libc++). The Command Line Tools alone have no Metal compiler | App Store. Open it once |
| Metal toolchain | The component of the selected Xcode (about 840 MB) | `xcodebuild`, below |
| CMake, Ninja | 3.28+, 1.11+ | Homebrew |
| PowerShell | 7.2+, for the state and delivery scripts | Homebrew |
| Git LFS | For the golden images | Homebrew |
| vcpkg | The `builtin-baseline` commit of `vcpkg.json` | `bootstrap_mac.sh install` |
| Slang | 2026.13.1, the Windows release, pinned by SHA-256 | `bootstrap_mac.sh install` |
| LLVM (only for formatting and analysis) | clang-format and clang-tidy 22.1.8, the CI release, pinned by SHA-256 | `bootstrap_mac.sh install-llvm` |

No Vulkan SDK is needed or used.

## Install

1. Install Xcode, open it once and accept its licence. The scripts use
   `/Applications/Xcode.app` even when `xcode-select` points to the Command Line Tools.
   Set `DEVELOPER_DIR` to choose another Xcode.
2. Install the Metal toolchain. Repeat this after each Xcode update.

   ```bash
   DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer xcodebuild -downloadComponent MetalToolchain
   ```

3. Install the Homebrew tools.

   ```bash
   brew install cmake ninja powershell git-lfs
   ```

   Then, in the clone, fetch the golden images. Without this they are small text files.

   ```bash
   git lfs install --local && git lfs pull
   ```

4. From the repository root, fetch the pinned vcpkg and Slang. They go to
   `~/Library/Caches/Aurore` (`AURORE_TOOLS_ROOT` changes it), without `sudo`. A vcpkg
   checkout you use for other projects is left alone.

   ```bash
   scripts/bootstrap_mac.sh install
   ```

5. To format or analyze code, also fetch LLVM: a 1.5 GB download, of which 132 MB stay.

   ```bash
   scripts/bootstrap_mac.sh install-llvm
   ```

   `AURORE_LLVM_BIN` names the `bin` directory of another LLVM. Both tools must have the same version, 20.1.8 or
   later, as on Windows. Homebrew's `clang-format` on `PATH` is not used.

## Build and test

After the installation, from the repository root:

```bash
scripts/dev.sh configure
```

```bash
scripts/dev.sh build
```

```bash
scripts/dev.sh test
```

They use the `macos-debug` preset. Add `--preset macos-release` for Release or `--preset macos-asan` for
AddressSanitizer, `--label <module>` or
`--filter <regex>` to run some tests, and `--fresh` to configure again from nothing. `dev.sh` finds Xcode and
the Metal toolchain and the pinned vcpkg and Slang itself. It shares built dependencies with the probe.
`AURORE_SLANGC` names another `slangc`, which must be the pinned release.

The build contains every engine module except the Vulkan backend, the SPIR-V shaders and their
Metal libraries (`.metallib`, the `metallib` format of each `manifest.json`), the C++ layouts
generated from them, the shader tools with Debug hot reload, and the editor. Every portable test runs, on the CPU: the renderer and the UI use a fake device, so this proves nothing about a GPU.

`-ffp-contract=off` keeps `a * b + c` as two roundings, as on x64. Without it arm64 fuses them, and a scene
generated from the same seed differs from the Windows one in its last bits.

### Editor

The editor needs a GPU with Metal 4. This command opens it on a fresh temporary copy of the Sandbox project, prints the folder, the log and the
process number, and at the end the exit code and the number of errors in the log:

```bash
scripts/dev.sh editor --scene Assets/Scenes/vegetation_scene.json
```

The view is lit. Its Unlit button shows the plain colours, without light, shadows, trees or grass, which is faster.

`--fixed-step`, `--render-size` and `--log-level` are those of the [Windows command](toolchain.md#editor-cli). `--detach` returns at once.
For a Debug or ASan build this command turns Metal's API validation on; the editor alone cannot, since its window comes first. Shader validation is slower and needs the variable:

```bash
MTL_SHADER_VALIDATION=1 scripts/dev.sh editor
```

- **Shortcuts:** Cmd takes the place of Ctrl, and the menus show it. The letters follow the keyboard layout, the movement keys of Play do not.
- **Resolution:** the view renders every pixel of a Retina display. View > Half Resolution renders half of them in each direction, for speed.
  It is an option on Windows too. A fixed `--render-size` ignores both, so its images do not depend on the display.
- **Settings:** the quality and the resolution are in `~/Library/Application Support/Aurore/editor_settings.json`. The layout is in `imgui.ini`, in the folder the
  editor was started from, as on Windows. View > Reset Layout brings the first arrangement back. A layout saved before the one of
  2026-12-25 is replaced once and kept beside it as `imgui.ini.bak`.

### Scenarios and golden images

Both work as [on Windows](../../tools/aurore_cli/README.md), from the root of the repository, and need a GPU with Metal 4 and a user session. A case takes about ten seconds:

```bash
build/macos-debug/tools/aurore_cli/aurore golden compare
```

- **Two sets:** every pixel has to match the Mac set in `tests/golden/metal/`, and the worst tile has to stay under the FLIP limit against the Windows set.
  `grass`, `grass_low` and `foliage` allow a few pixels ([KI-0029](../known-issues.md#ki-0029--three-vegetation-scenes-do-not-repeat-every-pixel-on-a-mac)).
- **Validation:** a Debug build turns Metal's API validation on. With `MTL_SHADER_VALIDATION=1` as well, only the FLIP limit applies, because shader validation changes some pixels. The report says so.
- **Update:** `aurore golden update` writes the Mac set only, and refuses to run with shader validation.

### Samples

The samples are those of Windows, plus `mac_platform_demo`. Each is in `build/macos-debug/samples/<name>/<name>`; start them from the root of the repository.
This one shows nine lit spheres with moving lights and shadows. H shows the lights of each cluster, G turns the shadows off and on, Escape quits:

```bash
MTL_DEBUG_LAYER=1 build/macos-debug/samples/lighting_demo/lighting_demo
```

These two end by themselves with exit code 0. The first compares the GPU's sky and fog with the CPU reference and prints `PASSED`:

```bash
MTL_DEBUG_LAYER=1 build/macos-debug/samples/atmosphere_check/atmosphere_check
```

```bash
MTL_DEBUG_LAYER=1 build/macos-debug/samples/volume_demo/volume_demo --frames 60
```

### Metal backend

The backend ([ADR-0051](../decisions/ADR-0051-metal-backend.md)) needs a GPU with Metal 4, so its GPU cases are hidden and CTest skips
them. Run them on a real Mac, with Metal's API and shader validation. All must pass:

```bash
MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1 MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1 build/macos-debug/tests/aurore_gpu_tests "[gpu]"
```

```bash
MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1 MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1 build/macos-debug/tests/aurore_tests "[gpu]"
```

```bash
MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1 MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1 build/macos-debug/tests/aurore_ui_tests "[gpu]"
```

This one opens a window for about four seconds. It is orange, then green, blue and violet, while it is resized, minimized and
restored. The case compares the colors that the display shows:

```bash
MTL_DEBUG_LAYER=1 build/macos-debug/tests/aurore_tests "[gui]"
```

The first drawing sample is the one of Windows. It shows a red, green and blue triangle, red at the top, until Escape:

```bash
MTL_DEBUG_LAYER=1 build/macos-debug/samples/triangle_demo/triangle_demo
```

- **Turn validation on in the environment.** Metal reads these variables with the first Metal device of the process, and AppKit makes one
  with the first window. `DeviceDesc::enable_validation` alone is enough only without a window. The log says `validation=true` or warns.
- **A wrong API call** stops the process with Metal's message on stderr.
- **A shader error** is logged under `GpuValidation`, like a Vulkan message. One case of `aurore_tests` causes one on purpose.

### Cases of each host

[tests/platform_cases.json](../../tests/platform_cases.json) lists every case that runs on one host only, with the reason and the check
that owns it. To verify it, export the cases of a Debug build on each host at the same revision (CI keeps
`msvc-debug-cases.csv` and `macos-debug-cases.csv` as evidence), then compare them:

```bash
pwsh -NoProfile -Command '& scripts/test_inventory.ps1 -Build build/macos-debug | Export-Csv build/mac-cases.csv'
```

```bash
pwsh -NoProfile -File scripts/compare_inventories.ps1 -Windows windows-cases.csv -Mac build/mac-cases.csv
```

It fails for a case missing on one host without a recorded reason, a test file that no host builds, an entry that no
longer applies, other labels and an empty list.

## Sanitizer, formatting and analysis

`macos-asan` is a Debug build with AddressSanitizer in the project, Catch2 and Jolt. The other ports are not
instrumented. Apple's runtime has no leak detection, and the undefined behavior sanitizer runs on Windows only.

```bash
scripts/dev.sh format
```

```bash
scripts/dev.sh tidy
```

`tidy` builds `macos-analysis`, then analyzes the units changed against `main` and those that read a changed
header. `--all` analyzes the whole project, including the Mac code that Windows never compiles. The policy is the one of
[toolchain.md](toolchain.md#static-analysis).

Memory and time from nothing, with 12 jobs on the M2 Pro (16 GB), dependencies already built, 2026-12-22:

| Command | Peak memory of its processes | Time |
|---|---|---|
| `build --preset macos-release` | 3.8 GB | 70 s |
| `build --preset macos-asan` | 4.1 GB | 76 s |
| `tidy --all`, 325 units | 4.9 GB | 5 minutes |

So one job needs about 0.4 GB. With less memory, set `CMAKE_BUILD_PARALLEL_LEVEL` for a build, or pass `-Jobs <n>` to
`scripts/verify_quality.ps1 -Check Tidy`.

## Window and input

`aurore_platform` is the SDL3 backend in [engine/platform/mac](../../engine/platform/mac/src/sdl_window.cpp)
(ADR-0047 Decision 2): one window at a time, on the main thread. Its tests use SDL's dummy video driver and a
virtual gamepad. `mac_platform_demo` shows a real window and logs its events:

```bash
build/macos-debug/samples/mac_platform_demo/mac_platform_demo
```

Click to capture the mouse, press Escape to release it and Escape again to quit. G and H show the open and save
dialogs on a temporary folder; the sample logs the choice and writes nothing. The log also names the display and gives its scale and the window's
place on the desktop, again after each move, change of display or change of resolution. Two checks need no user. CTest
runs the first one. The second opens real windows and file dialogs for a few seconds and takes the focus, so CTest leaves it out.
AppKit lets no program accept a file dialog in the background: choosing a file and the overwrite question are checked by hand.

```bash
build/macos-debug/samples/mac_platform_demo/mac_platform_demo --hidden --frames 5
```

```bash
build/macos-debug/tests/aurore_platform_tests "[gui]"
```

Keys are physical: `Key::W` is the key a US keyboard labels W, whatever the layout types. Relative motion includes
the system's pointer acceleration ([KI-0027](../known-issues.md)).

## Local automation

The [`aurore` tool](toolchain.md#editor-cli) talks to a process of the same user through a Unix socket (ADR-0047 Decision 5).
Every editor command works with the [Mac editor](#editor). A test fixture stands in for it where no GPU has Metal 4. It has the real endpoint, JSON-RPC, command registry and frame loop,
but no scene: an editor command such as `scene new` answers `Method not found` with exit code 1. Start it in one terminal and leave it running:

```bash
build/macos-debug/tests/aurore_automation_fixture
```

Then call it from another one. Without `--pid`, exactly one endpoint must be live. With none, the answer is `No running editor found`.

```bash
build/macos-debug/tools/aurore_cli/aurore run fixture.echo '{"text":"hello"}'
```

```bash
build/macos-debug/tools/aurore_cli/aurore run fixture.quit
```

`aurore mcp` works the same way. The project's `.mcp.json` names the Windows build, so a Mac needs an entry of its own. For Claude Code, a local entry with the same name replaces it:

```bash
claude mcp add --scope local aurore -- "$PWD/build/macos-debug/tools/aurore_cli/aurore" mcp
```

- **Endpoint:** `aurore/editor-<pid>.sock` in the user's Darwin cache folder (`getconf DARWIN_USER_CACHE_DIR`), whatever `TMPDIR` says.
  The folder must be a real one of this user with mode 0700, or both ends refuse it. There is no network listener.
- **Peers:** each end checks the user of the other before any message, and the client also checks the process number.
- **After a crash** the socket file stays and refuses connections. The tool skips it and never removes it. Only a process that
  gets the same number replaces it.

## Check and probe

`scripts/bootstrap_mac.sh check` (`verify_environment.ps1` runs it on a Mac) lists each tool with its version, architecture and
digest. It exits 1 with the command to run when one is missing, old, unpinned or not arm64.

`scripts/bootstrap_mac.sh probe` then builds [tools/mac_probe](../../tools/mac_probe/CMakeLists.txt)
against the repository's own manifest and runs it: the C++23 library operations of the
engine, enkiTS, a Jolt simulation and every other portable port. It fails if a Windows or
Vulkan port enters the Mac closure, and compiles one shader per stage to a Metal
library. It opens no window and needs no GPU. Expect `PASS` lines, then `Mac probe passed.`

It also builds `aurore_metal_probe`, which measures the Metal 4 conventions of the backend (0048:T004) and needs a real GPU.
Run it after the probe. `MEASURED` lines are the same on each run; `INFO` lines hold the device and the times:

```bash
MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1 MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1 build/mac-probe/aurore_metal_probe build/mac-probe/shaders
```

Without the last variable the messages of shader validation go to the system log only, and a run looks clean. Exit code 1 is a result
that contradicts the backend's design, 2 a machine without Metal 4. The [results](../../.specify/specs/0048-metal-backend/research.md#measured-on-the-m2-pro-t004-2026-12-23) are in the research of 0048.

Add `--clean` after a change of compiler or port: every dependency is rebuilt from
source and nothing prebuilt is reused. `scripts/test_bootstrap_mac.sh` runs the
rejection cases without the network.

## CI

[ci.yml](../../.github/workflows/ci.yml) checks the portable code on GitHub-hosted Macs. They are the standard
`xcode-27` machines, which are free for a public repository; the `-xlarge` ones are not. A pull request that changes only
Windows files or documentation starts none of these jobs, and one that changes only Mac files starts no Windows job
([rules](toolchain.md)). `quality-gate` requires every job that applies:

| Job | Code pull request | Daily and manual runs |
|---|---|---|
| Build and tests | `macos-debug`, `macos-asan` | the same and `macos-release` |
| `macos-quality` | clang-format on every file, clang-tidy on the changed units and those that read a changed header. If the Windows jobs run too, only those that Windows does not cover | clang-format and clang-tidy on every file and unit, without the kept results |
| `test-inventory` | The [cases of both hosts](#cases-of-each-host) at the same commit, if the change needs both | The same |

The analysis uses the `macos-debug` build, which has the same options as `macos-analysis`, and so shares its caches.
A pull request uses three Macs. GitHub runs only a few at once for one account, so avoid adding more.

[`setup-macos`](../../.github/actions/setup-macos/install.sh) selects the Xcode recorded there by version and build,
runs `bootstrap_mac.sh install`, downloads the Metal toolchain of that Xcode and adds sccache, pinned by SHA-256. The `macos-quality` job adds the LLVM of `bootstrap_mac.sh install-llvm`, which has the version of the Windows jobs. A job stops when the image drops that Xcode:
verify another one with `bootstrap_mac.sh probe`, then change the version and the build together.

| Hosted machine, 2026-12-22 | Value |
|---|---|
| Image | `xcode-27`, 20261216.0451.1, macOS 27.0.1 |
| Machine | Apple M1 (virtual), 3 cores, 7 GB of memory |
| GPU | "Apple Paravirtual device", family Apple5, no Metal 4 (2026-12-23): the Metal backend cannot run there |
| Xcode | 27.3 (27C47); the image selects 27.1 by default |
| Metal toolchain | Missing: `setup-macos` downloads the component (about 840 MB) in each job |
| Missing tools | sccache, the pinned vcpkg and Slang |
| Free disk | 41 GB before the build |
| Job time with empty caches | `macos-debug` 20 minutes, `macos-release` 17, `macos-asan` 16. `macos-quality` 27 minutes, of which 16 analyze all 326 units |
| Job time with full caches | `macos-debug` about 5 minutes, before the editor was part of it |
| Editor | About 3% of the compile time of a Debug build (2026-12-24) |
| Peak memory of a full build | Debug 1.4 GB, Release 1.6 GB, ASan 2.2 GB |

Windows, input, GPU work and performance are checked on a real Mac (ADR-0048 amendment).

## Dependencies by platform

`vcpkg.json` restricts Vulkan, VMA, GameInput and the Win32 and Vulkan ImGui bindings to
Windows, and SDL3, its ImGui binding and metal-cpp to macOS. Both platforms share the registry baseline and the
overlays for tinygltf, Jolt and NVIDIA FLIP; metal-cpp has its own, whose pin moves with the SDK of Xcode. The Jolt overlay moved 5.6.0 to 5.7.0 on 2026-12-22 and
the probe passed again; the table below records the earlier run. On macOS Jolt is built with its
`rtti` feature, which the engine's job adapter needs. macOS uses the stock `arm64-osx` triplet: static libraries, built
for the macOS version of the build machine.

## Verified configuration

0047:T003, 2026-12-21.

| Item | Value |
|---|---|
| Machine | Apple M2 Pro, 16 GB, macOS 27.3.1 (26C91) |
| Xcode, SDK | 27.3 (27C47), macOS SDK 27.3. Deployment target 27.3 (the host's) |
| Compiler | AppleClang 21.0.0 (clang-2100.5.3.3) |
| Metal | 32023.928, `metal` SHA-256 `0e74f7be1ed1cf5b104056f0fd3a06759d9fe8c782b6ecd6c7acc742ccda3a3f` |
| Slang | 2026.13.1, archive SHA-256 `cf58b42ba87f66f58e0de297da57f4a5c92d00b7e7f38a708d2a4244abd8d003`, `slangc` SHA-256 `1a244ac01f11bbf96bc1a3f71e2aa509285ad4f7f1f3914dc4f8b592cf7da4a1` |
| CMake, Ninja, PowerShell | 3.31.6, 1.13.2, 7.7.1 |
| vcpkg | `b81cab76a175645e047601da8f982ad86bff1cc3`, tool 2026-07-13, triplet `arm64-osx` |
| Ports | enkiTS 1.12, Jolt 5.6.0, SDL3 3.4.12, ImGui 1.92.8 docking, ImGuizmo 1.10, glm 1.0.3, spdlog 1.17.0, fmt 12.2.0, nlohmann-json 3.12.0, tinygltf 3.0.0, stb 2024-07-29, mikktspace 2020-10-06 |
| Clean probe | 81 s, 1.6 GB peak for the build processes, sources already downloaded |
| Cached probe | 9 s, 0.5 GB peak |
