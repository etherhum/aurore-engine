# Research: 0050 - Simplified plants

2026-12-24, M2 Pro, revision `3b5f1324`. The measurements use the method of [frame times on the Mac](../../../docs/performance/mac-frame-times.md): `macos-release`, 1398 MHz, 2462x1184, High.

## The cost is the triangles

Every plant is drawn with all its triangles, in the main view and in each cascade that sees it. There is no simplified version.

| Plant | Triangles | In the scene | Casts shadows |
| --- | --- | --- | --- |
| Small Tree | 2,062,487 | 13 | yes |
| Fir Sapling A, B, C | 124,743 to 157,402 | 48 | yes |
| Shrub | 156,012 | 59 | yes |
| Dandelion A to E | 2,080 to 23,542 | 1,074 | no |
| Fern A to D | 784 to 2,384 | 1,024 | no |

The casters add up to 43 million triangles. A temporary patch drew only the first part of each plant's index range. It measures the cost, not the image. One run each, GPU ms:

| Share of the triangles | `grass`: frame | shadows | main pass | `foliage`: frame | shadows | main pass |
| --- | --- | --- | --- | --- | --- | --- |
| all | 49.9 | 34.4 | 8.0 | 45.7 | 31.7 | 7.7 |
| 1/2 | 26.7 | 17.3 | 4.5 | 25.9 | 15.9 | 3.9 |
| 1/10 | 7.8 | 3.3 | 1.7 | 7.7 | 3.2 | 1.2 |
| 1/50 | 5.0 | 1.2 | 1.4 | 5.3 | 1.1 | 1.2 |

- The time follows the triangles almost in proportion. **About a tenth of them meets the 8.33 ms goal**, without a change to the shadows.
- The grass blades cost 0.1 to 0.4 ms of the shadows: they need no work.

## The foliage is made of separate leaves

Pieces that share no vertex position, counted in the glTF files:

| Part | Triangles | Separate pieces | Median triangles per piece |
| --- | --- | --- | --- |
| Small Tree, leaves | 1,939,380 | 30,250 | 19 |
| Small Tree, trunk | 28,293 | 1 | 28,293 |
| Fir Sapling A, twigs | 156,856 | 17,871 | 8 |
| Shrub | 156,012 | 1,440 | 72 |
| Fern B | 2,384 | 20 | 128 |

A mesh simplifier merges neighbouring triangles of one surface. It suits the trunk, the stems and leaves of many triangles. It cannot merge two leaves, so for the smallest versions some pieces must go.

- **Fewer, larger leaves.** Pixar removes a part of the elements in a stable random order and enlarges the others, so that the total area stays
  ([Cook et al. 2007](https://graphics.pixar.com/library/StochasticSimplification/paper.pdf)). With a share λ of the leaves kept, each grows by √(1/λ) ([Hasselgren et al. 2021](https://arxiv.org/pdf/2104.03989) describes it so).
- **Unreal** has the same problem and gives the lost area to the remaining triangles ("Preserve Area", [Nanite foliage](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-foliage)).
- **meshoptimizer** ([README](https://github.com/zeux/meshoptimizer), MIT): `meshopt_simplify` and its attribute-aware variant keep the original vertices, so versions share one vertex buffer.
  They return an error relative to the size of the mesh, which can be turned into pixels to choose a version. Pruning removes isolated pieces but does not give back their area.
  The pinned vcpkg baseline has version 1.2.
- **Shadows elsewhere.** CryEngine draws trees in shadow maps with simpler stand-ins, 1,890 triangles for 10,218 ([shadow proxies](https://cryengine.com/docs/static/engines/cryengine-3/categories/1114113/pages/21268752)).
  Cyberpunk 2077 caches distant shadows ([SIGGRAPH 2021](https://history.siggraph.org/wp-content/uploads/2022/06/2021-Talks-Dybisz_Shadows-Optimizations-in-Cyberpunk-2077.pdf)). The figures above show that the first is enough here.

## What the code allows

- `VegetationFeature` culls on the GPU, once per view, and draws each part indirectly. Each part reserves one output slot per stored plant in each view, 96 bytes each, with a cap of 512 MiB. Several versions must not multiply that memory.
- `InstanceData` carries one 32-bit foliage word: distance fade and flexibility, 16 bits each. The cross-fade needs a place in it.
- Meshes are decoded from their source at each load on a worker; no decoded data is cached. The sidecar records a content hash, which can name a cache entry.
- [ADR-0037](../../../docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md) already names simplified meshes as the answer when the frame time misses its target.

## The versions (T001)

2026-12-25, M2 Pro. Triangles of each part's versions, and the error that chooses them:

| Part | Original | About 1/4 | About 1/16 | About 1/64 | Time, Release / Debug |
| --- | --- | --- | --- | --- | --- |
| Small Tree, leaves | 1,939,380 | 482,661 (4 mm) | 121,211 (23 mm) | 30,302 (46 mm) | 2.4 s / 6.8 s, whole model |
| Small Tree, branches | 94,814 | 22,578 (9 mm) | 5,706 (56 mm) | 1,385 (156 mm) | |
| Small Tree, trunk | 28,293 | 7,072 (5 mm) | 1,767 (13 mm) | none: area | |
| Fir Sapling A, twigs | 156,856 | 39,082 (3 mm) | 9,597 (13 mm) | 2,197 (32 mm) | 0.3 s / 1.4 s, the three firs |
| Shrub | 156,012 | 38,904 (0.7 mm) | 9,603 (2 mm) | 2,422 (6 mm) | 0.1 s / 0.4 s |
| Dandelion A | 23,542 | 5,827 (0.8 mm) | 1,471 (3 mm) | none: area | under 0.2 s, the five |
| Fern B | 2,384 | 596 (11 mm) | 149 (62 mm) | 47 (389 mm) | under 0.1 s, the four |

- **They stop early** when the area would change by more than 10% (trunk, dandelions, the wood of the firs) or when fewer than 16 triangles would remain (small ferns).
- **At the distance where the error is about one pixel** the pairs are hard to tell apart (original on the left, 1892x1082, 60 degrees). The number of foliage pixels stays within 20% of the original's. Fir twigs are about 10% darker from 1/16.
- **Twigs and needles need different care.** When all pieces grew alike, the twigs of the fir stuck out of its outline.

![Each version beside its original, at the distance where its error is about one pixel](plant-versions.jpg)

## The cache (T002)

2026-12-25, M2 Pro, `vegetation_scene.json` with its five plant models, from the start of the editor:

| | First opening | Second opening |
| --- | --- | --- |
| Scene loaded, Release | 4.8 s | 4.2 s |
| Versions ready, Release | 11.1 s | with the scene |
| Scene loaded, Debug | 19.4 s, two editors at once | 18.1 s |
| Versions ready, Debug | 48.5 s, two editors at once | with the scene |

The five files take 63 MB on the disk, and the versions 60 MiB of the asset budget. For the Small Tree, the hash, the file and the copy
add 50 ms to an import of 2.3 s in Release, and 0.4 s to 6.2 s in Debug.

## Drawing them (T003)

2026-12-26, M2 Pro, Release, visible editor at 1892x1082, High, limits of one pixel and one shadow map texel. The same build without and with the versions, GPU ms, one run each:

| View | Frame, about | Shadows | Main pass | Culling |
| --- | --- | --- | --- | --- |
| `grass` | 35 to 6 | 26.6 to 2.1 | 6.6 to 1.6 | 0.1 to 0.2 |
| `foliage` | 37 to 7 | 28.3 to 1.8 | 6.7 to 2.9 | 0.1 to 0.2 |

- **No jump.** Over 60 steps from 5 to 45 m from a tree, the difference with the originals never changes suddenly. It stays under 1 of 255 levels on average.
- **A shadow changes version only from one cascade to the next**, because the size of a cascade's texels does not depend on the distance. The shadows need no cross-fade.

## On Windows (T005)

2026-12-26, RX 7900 XTX, Windows 11, `msvc-release`, 2462x1184, High (`grass_low`: Low). Median GPU time of a frame in ms, lowest and highest of three runs. A temporary patch logged the times and presented without waiting for the display.

| Scene | Before M50 (`162b2fc3`) | With the versions (`9ba487c6`) |
| --- | --- | --- |
| `foliage` | 7.12 to 7.20 | 1.37 to 2.28 |
| `grass` | 7.68 to 7.78 | 1.27 to 1.36 |
| `grass_low` | 4.28 to 4.57 | 0.75 to 1.27 |

The slower runs with the versions also have frames as fast as the others: this load is too light to keep the GPU at its top clock.

**The hosts made different plants.** Against the new Windows images, `foliage` of the Mac set reached 0.095 by FLIP, over the limit of 0.075. arm64 clang fuses `a * b + c` into one rounding.
The project turns that off for its own code, but vcpkg compiled meshoptimizer without the flag. Proof on Windows, with meshoptimizer 1.2 built by clang-cl, worst tile against the Mac set of T004:

| meshoptimizer | `foliage` | `grass` | `grass_low` |
| --- | --- | --- | --- |
| as shipped on Windows; clang-cl without fusing gives the same `foliage` image | 0.095 | 0.051 | 0.063 |
| clang-cl with fusing, as on the Mac | 0.039 | 0.042 | 0.049 |

An overlay port now turns the fusing off on the Mac, and a test holds the versions of three plants to the same values on both hosts. The Mac references still show the old plants: T005a renews them.

MikkTSpace, also from vcpkg, is still fused on the Mac. Its tangents differ slightly, so the importer welds the shrub into 105,998 vertices there and 105,887 on Windows.
The simplifier merges vertices by place and texture coordinates, so the versions stay the same; the test therefore compares places, not vertex numbers. Unfusing it would change every normal-mapped image of the Mac.
