# Third-party notices for dependencies that need more than a package name

Aurore's dependencies are pinned by `vcpkg.json` and its `builtin-baseline`
([toolchain](toolchain.md)). This file records the notice and provenance of a dependency
whose licence requires one to travel with the project. Add an entry when approving such a
dependency (AGENTS.md section 7).

## mikktspace (added by 0022:T003, approved in ADR-0021 section 5, 2026-11-03)

- **Use:** tangent-space generation at glTF import (`engine/assets/src/tangent_generation.cpp`);
  linked privately into `aurore_assets` through the CMake target `mikktspace::mikktspace`. No
  header of it is exposed by an Aurore header.
- **Source:** the vcpkg port `mikktspace` (version-date 2020-10-06, port-version 3, present at the
  pinned baseline `b81cab76a175645e047601da8f982ad86bff1cc3`), which builds the upstream
  [mmikk/MikkTSpace](https://github.com/mmikk/MikkTSpace) commit
  `3e895b49d05ea07e4c2133156cfa94369e19e409` (a static C library, `mikktspace.c`/`.h`).
- **Licence:** zlib-style, copyright (C) 2011 Morten S. Mikkelsen. The notice in `mikktspace.h`
  (installed by the port as its `copyright` file) reads: "This software is provided 'as-is',
  without any express or implied warranty. In no event will the authors be held liable for any
  damages arising from the use of this software. Permission is granted to anyone to use this
  software for any purpose, including commercial applications, and to alter it and redistribute
  it freely, subject to the following restrictions: 1. The origin of this software must not be
  misrepresented; you must not claim that you wrote the original software. If you use this
  software in a product, an acknowledgment in the product documentation would be appreciated but
  is not required. 2. Altered source versions must be plainly marked as such, and must not be
  misrepresented as being the original software. 3. This notice may not be removed or altered
  from any source distribution."
- **Acknowledgment (appreciated, not required):** tangent generation uses MikkTSpace by Morten S.
  Mikkelsen.
- **Alterations:** none; Aurore uses the library unmodified through the vcpkg port.

## metal-cpp (added by 0048:T004, approved in ADR-0051 Decision 3, 2026-12-23)

- **Use:** Apple's C++ interface for Metal, on macOS only: the probe of [tools/mac_probe](../../tools/mac_probe/CMakeLists.txt)
  and, from 0048:T005, the private sources of the Metal backend. No header of it is exposed by an Aurore header.
- **Source:** the overlay port `vcpkg-overlays/metal-cpp`, which installs the headers of
  [apple/metal-cpp](https://github.com/apple/metal-cpp) at commit `8cdde68ae36a636c84cbb48ebcbc8f3b60251ea0`
  (`release/metal-cpp_macOS27.0.1_iOS27.0.1`) under `include/metal-cpp`.
- **Licence:** Apache License 2.0, copyright Apple Inc. The port installs `LICENSE.txt` as its `copyright` file. A binary that
  contains this code must come with a copy of the licence. The repository has no NOTICE file.
- **Alterations:** none.
