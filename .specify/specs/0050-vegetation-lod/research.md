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

## Not known yet

- How long the simplification takes in Release and Debug, and what the smallest versions look like: T001.
- Whether a direct change of version shows in the shadows: T003.
- The frame times on the RX 7900 XTX: T005.
