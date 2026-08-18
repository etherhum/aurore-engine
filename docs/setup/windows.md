# Windows Setup Guide (Aurore)

Step-by-step for a fresh Windows 11 machine. See `docs/setup/toolchain.md`
for the full version table and rationale.

1. Install Git: `winget install Git.Git`
2. Install Visual Studio 2026 with the "Desktop development with C++"
   workload, and check the "C++ Clang tools for Windows" optional
   component.
3. Install CMake: `winget install Kitware.CMake`
4. Install Ninja: `winget install Ninja-build.Ninja`
5. Clone vcpkg and bootstrap it:
   ```powershell
   git clone https://github.com/microsoft/vcpkg C:\dev\vcpkg
   C:\dev\vcpkg\bootstrap-vcpkg.bat
   [Environment]::SetEnvironmentVariable("VCPKG_ROOT", "C:\dev\vcpkg", "User")
   ```
6. Install the Vulkan SDK from https://vulkan.lunarg.com/sdk/home — the
   installer sets `VULKAN_SDK` automatically. Restart your shell after.
7. Install RenderDoc from https://renderdoc.org/.
8. Install the latest AMD Adrenalin driver (or your GPU vendor's
   equivalent) from your GPU vendor.
9. Clone this repository and open a new terminal (so environment
   variables are picked up).
10. Run `./scripts/verify_environment.ps1` and resolve any FAIL entries.
11. Configure: `cmake --preset msvc-debug`
12. Build: `cmake --build --preset msvc-debug`
13. Test: `ctest --preset msvc-debug --output-on-failure`

See `docs/setup/vulkan.md`, `docs/setup/debugging.md`, and
`docs/setup/profiling.md` for deeper detail on those specific areas
(authored as those areas become relevant, starting Phase 2).
