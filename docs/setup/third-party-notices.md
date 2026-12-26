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

## Inter (added by 0051:T002, approved in ADR-0054, 2026-12-24)

- **Use:** the text of the editor's interface, `assets/fonts/Inter-Regular.ttf`.
- **Source:** `extras/ttf/Inter-Regular.ttf` of the release archive `Inter-4.1.zip` of
  [rsms/inter](https://github.com/rsms/inter/releases/tag/v4.1); the file's SHA-256 is
  `40d692fce188e4471e2b3cba937be967878f631ad3ebbbdcd587687c7ebe0c82`.
- **Licence:** SIL Open Font License 1.1, copyright The Inter Project Authors:
  [Inter-LICENSE.txt](../../assets/fonts/Inter-LICENSE.txt) travels with the font. The font may not be sold by itself.
- **Alterations:** none.

## Lucide (added by 0051:T002, approved in ADR-0054, 2026-12-24)

- **Use:** the icons of the editor's interface, `assets/fonts/Lucide.ttf`, by the names in `editor/kit/icons.hpp`.
- **Source:** `lucide.ttf` of the release archive `lucide-font-1.96.0.zip` of
  [lucide-icons/lucide](https://github.com/lucide-icons/lucide/releases/tag/1.96.0); the file's SHA-256 is
  `1ea165e79a2bec2a581d4a4f5c1c42081939eb8d75d258b074f3bc9cefe2f9cb`.
- **Licence:** ISC, copyright Lucide Icons and Contributors; the icons that come from Feather are MIT, copyright Cole Bemis:
  [Lucide-LICENSE.txt](../../assets/fonts/Lucide-LICENSE.txt) travels with the font.
- **Alterations:** none.

## meshoptimizer (added by 0050:T001, approved in ADR-0053, 2026-12-24)

- **Use:** the simplified versions of plants (`engine/assets/src/plant_versions.cpp`); linked privately into `aurore_assets`.
  No header of it is exposed by an Aurore header.
- **Source:** the vcpkg port `meshoptimizer` 1.2 at the pinned baseline, which builds
  [zeux/meshoptimizer](https://github.com/zeux/meshoptimizer). Its `gltfpack` tool is not built.
- **Licence:** MIT, copyright (c) 2016-2026 Arseny Kapoulkine. The port installs the text as its `copyright` file. A copy of
  the library must come with it.
- **Alterations:** none in its source. Our overlay port (`vcpkg-overlays/meshoptimizer`) patches the build of `gltfpack`, as vcpkg does,
  and turns fused multiply-adds off on the Mac, so that both hosts make the same plants (0050:T005).
