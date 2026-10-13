# Windows Setup Guide (Aurore)

Step-by-step for a Windows 11 x64 machine. Protocol amendment: 2026-10-06.
See [toolchain.md](toolchain.md) for required versions and exact quality gates.

1. Install Git: `winget install Git.Git`.
2. Install Visual Studio 2026 with **Desktop development with C++**, the x64
   MSVC toolset and Windows SDK. Install a full LLVM distribution containing
   clang-cl, clang-format, clang-tidy and compiler-rt with **identical tool
   versions in one bin directory**; the optional VS Clang component is usable
   only if it meets those toolchain/runtime requirements.
3. Install CMake: `winget install Kitware.CMake`.
4. Install Ninja: `winget install Ninja-build.Ninja`.
5. Install PowerShell 7: `winget install Microsoft.PowerShell`.
6. Clone vcpkg and bootstrap it:
   ```powershell
   git clone https://github.com/microsoft/vcpkg C:\dev\vcpkg
   C:\dev\vcpkg\bootstrap-vcpkg.bat
   [Environment]::SetEnvironmentVariable('VCPKG_ROOT', 'C:\dev\vcpkg', 'User')
   ```
7. Install LunarG Vulkan SDK 1.4.357.0+ from
   https://vulkan.lunarg.com/sdk/home. Include the validation layers, SDK
   binaries and Slang compiler. The installer sets `VULKAN_SDK`; verify
   `%VULKAN_SDK%\Bin\slangc.exe` exists and meets the documented minimum.
8. Install a current GPU driver from your vendor. RenderDoc from
   https://renderdoc.org/ is recommended for manual rendering verification.
9. Clone this repository, restart your terminal after environment changes,
   and **initialize the x64 Visual Studio developer environment**. An ordinary
   PowerShell terminal is insufficient for the Ninja presets.
10. After initializing the developer shell, select the full LLVM installation
    as shown below. From the repository root, run
    `./scripts/verify_environment.ps1` and resolve every FAIL before configuring.
    Its Vulkan summary proves loader/device enumeration, not clean rendering;
    optional GPU inventory and RenderDoc presence are not runtime proof.
11. Configure: `cmake --preset msvc-debug`.
12. Build: `cmake --build --preset msvc-debug`.
13. Test: `ctest --preset msvc-debug --output-on-failure`.
14. Run formatting, clang-tidy, and both Debug sanitizer gates using the exact
    commands in [toolchain.md](toolchain.md). Do not report any unrun gate as
    passed. ASan's DLL directory must be on PATH before build/test discovery.

## Opening an x64 developer shell

Open **x64 Native Tools Command Prompt for VS 2026**, then run `pwsh` from it;
PowerShell inherits the compiler/SDK environment. Alternatively, in PowerShell 7:

```powershell
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -ne 0 -or -not $vsPath) { throw 'MSVC x64 workload not found.' }
$devShell = Join-Path $vsPath 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll'
Import-Module $devShell
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
```

Check that `VSCMD_ARG_TGT_ARCH` is `x64` and `INCLUDE`/`LIB` are populated.
Then put the chosen full LLVM installation first on PATH; Visual Studio's
developer-shell initialization may otherwise select different bundled tools:

```powershell
# Use the actual bin directory of your selected full LLVM installation.
$llvmBin = 'C:\Program Files\LLVM\bin'
if (-not (Test-Path (Join-Path $llvmBin 'clang-cl.exe') -PathType Leaf)) {
    throw "LLVM installation not found at $llvmBin"
}
$env:PATH = "$llvmBin;$env:PATH"
# VS initialization can select its bundled vcpkg; reselect the checkout you bootstrapped.
$env:VCPKG_ROOT = 'C:\dev\vcpkg' # Replace with your actual checkout.
# If this terminal did not inherit VULKAN_SDK, set the installed SDK root here.
# $env:VULKAN_SDK = 'C:\VulkanSDK\1.4.357.0'
./scripts/verify_environment.ps1
if ($LASTEXITCODE -ne 0) { throw 'Mandatory environment checks failed.' }
```

The diagnostic records the first-resolved application path/version for each
LLVM tool and fails if the three versions or bin directories differ. When
switching LLVM installations, refresh the affected CMake caches as documented
in [toolchain.md](toolchain.md); the sanitizer runtime must match the configured
compiler. For CI's service account, install tools/environment variables
machine-wide rather than relying on interactive user PATH; see
[self-hosted-runner.md](self-hosted-runner.md).

## Vulkan diagnosis and manual frame capture

The mandatory environment checker runs the SDK's supported `--summary` probe,
not `--help` (which may legitimately return 1). No native failure is ignored.
To repeat the loader/device query interactively:

```powershell
$info = Join-Path $env:VULKAN_SDK 'Bin/vulkaninfo.exe'
if (-not (Test-Path $info)) { $info = Join-Path $env:VULKAN_SDK 'Bin/vulkaninfoSDK.exe' }
& $info --summary
if ($LASTEXITCODE -ne 0) { throw 'Vulkan device diagnosis failed.' }
```

A summary establishes only the reported loader/device information; it is not a
clean rendering-validation pass. After building `msvc-debug`, launch
`build/msvc-debug/samples/triangle_demo/triangle_demo.exe` from the repository
root in an interactive desktop session. For a frame capture, open RenderDoc,
set that executable and the repository working directory in **Launch
Application**, launch it and capture a frame. Retain the capture plus console
validation output and actual observed behavior in the owning feature evidence.
Do not disable warnings, assume a missing validation layer is acceptable, or
interpret the demo's exit status alone as clean validation.

There is no registered golden-image or service-account GPU validation harness.
Use the approved feature-specific manual procedure for rendering/editor work,
including actual save/reload where required; these installation instructions do
not discharge those acceptance gates. CPU benchmarking instructions and the
baseline write warning are in [toolchain.md](toolchain.md).
