# Windows Development Toolchain (Aurore)

This is the reproducible reference for the Aurore dev environment. Update
this file whenever a tool version changes; `scripts/verify_environment.ps1`
checks a subset of this automatically.

Researched/verified: 2026-08-18.

| Tool | Recommended version | Why | Install |
|---|---|---|---|
| Windows | 11 | Primary target platform (ADR-0001) | — |
| Visual Studio | 2026 (18.6+), "Desktop development with C++" workload | Ships MSVC v145 toolset + bundled Clang | visualstudio.microsoft.com |
| MSVC | Build Tools 14.51+ | Near-complete C++23 via `/std:c++23preview` (ADR-0001) | via VS Installer |
| Clang | 20.1.8 (bundled with VS2026) or standalone LLVM | Secondary CI compiler, catches portability bugs | bundled, or llvm.org |
| CMake | >= 3.28 | `CMakePresets.json` v6 schema, modern FetchContent | cmake.org or `winget install Kitware.CMake` |
| Ninja | latest | Fast, simple generator used by all presets | `winget install Ninja-build.Ninja` |
| Git | latest | Source control | `winget install Git.Git` |
| vcpkg | pinned via `builtin-baseline` in `vcpkg.json` | Primary dependency manager (ADR-0002) | github.com/microsoft/vcpkg, set `VCPKG_ROOT` |
| Vulkan SDK | 1.4.357.0+ (LunarG) | Vulkan 1.4 core, validation layers, GFXReconstruct | vulkan.lunarg.com, sets `VULKAN_SDK`. Note: recent SDKs ship `vulkaninfoSDK.exe`, not `vulkaninfo.exe`. |
| `slangc` (Slang compiler) | bundled with the Vulkan SDK above (confirmed: `%VULKAN_SDK%\Bin\slangc.exe`, version `2026.13.1` as of SDK 1.4.357.0) | Build-time shader compilation, Slang -> SPIR-V, per ADR-0007 (M5 shader system) | bundled with Vulkan SDK, no separate install |
| Vulkan Validation Layers | bundled with SDK | Mandatory — never disable to hide errors (constitution) | bundled |
| RenderDoc | latest | Frame capture/debugging | renderdoc.org |
| AMD GPU tooling | AMD Software: Adrenalin Edition (latest) + Radeon GPU Profiler | Primary dev GPU is AMD RX 7900 XTX | amd.com |
| Tracy Profiler | latest | CPU/GPU frame profiling | github.com/wolfpld/tracy (integrated via vcpkg/FetchContent when Phase 1 needs it) |
| Catch2 | v3.7.1 (pinned in `tests/CMakeLists.txt`) | Test framework | via FetchContent |
| clang-format / clang-tidy | bundled with LLVM/VS | Formatting + static analysis, enforced in CI | bundled |
| PowerShell | 5.1+ (or 7+) | Scripts under `scripts/` | built into Windows |
| Python | not required yet | Add only if a future tool needs it (justify first) | — |
| Node.js | not required yet | Add only if a future tool needs it (justify first) | — |

## Environment variables required

- `VCPKG_ROOT` — path to your vcpkg checkout.
- `VULKAN_SDK` — set automatically by the LunarG installer.

## Verifying your setup

Run:

```powershell
./scripts/verify_environment.ps1
```

This prints PASS/WARN/FAIL for each tool above. Do not start significant
engine development while any FAIL is present.

## Notes

- GitHub Actions Windows runners do not include the Vulkan SDK by default;
  CI installs it explicitly (see `.github/workflows/ci.yml`). The pinned
  installer version there should be kept in sync with this table.
- NVIDIA Nsight is optional/not applicable as the primary dev GPU is AMD;
  add it only if testing on NVIDIA hardware becomes necessary.
