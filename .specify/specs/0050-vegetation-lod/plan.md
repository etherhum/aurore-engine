# Plan: 0050 - Simplified plants for distance and shadows

Status: APPROVED (2026-12-24) — [decision batch](spec.md#decisions), [ADR-0053](../../../docs/decisions/ADR-0053-plant-levels-of-detail.md)

## Design

- **Versions.** Up to four per part of a plant: the original, then about 1/4, 1/16 and 1/64 of its triangles. A part stops earlier when a step no longer helps. T001 may move the steps with images as evidence.
- **Making them.** In `assets`, on the CPU, without the RHI. Surfaces go through `meshopt_simplifyWithAttributes`. When a part has many separate pieces and the simplifier stops short,
  a stable share of the pieces goes and the others grow by √(1/λ) around their own centre. Pieces more than four times as large as the typical one, such as the twigs of the fir, go last and keep their size (T001).
  A part has no version whose area differs by more than 10%. Each version records its error in metres. The result is the same bytes for the same input on both hosts: an overlay port compiles meshoptimizer without fused multiply-adds on the Mac, and a test pins three plants of the Sandbox (T005).
- **Buffers.** Simplified surfaces reuse the original vertices; enlarged leaves add their own. All versions of a mesh share its three buffers. `first_index`, which scenes store, does not change.
- **Cache.** `~/Library/Caches/Aurore/plants/` on macOS, `%LOCALAPPDATA%\Aurore\Cache\plants\` on Windows. The name of a file is one hash of the imported mesh, the algorithm version and the settings. Written to a temporary file, then renamed.
  A file that is missing, short, damaged or of another version is made again. A plant draws its original version until the others are ready.
  Kept versions load with the mesh. The others start once the scene is loaded and read the model again, so that no model waits in memory; then the three buffers are replaced (T002).
- **Choosing.** In `vegetation_cull.comp.slang` and its C++ twin. Main view: the coarsest version whose error stays under a limit in pixels. A cascade: the same with the size of its texels. The limits belong to `VegetationQuality`: 2, 1.5, 1 and 0.5 pixels from Low to Ultra, and 1.5 texels (Ultra: 1) (T004).
- **Changing.** In the main view a plant near a limit is drawn in two versions with opposite dither patterns, in the fragment stage that already dithers the distance fade.
  Parts with an opaque material use the stage that discards too, so they now also fade out at the end of the draw distance.
  In the shadows the version changes directly: within a cascade it never does (T003).
- **Memory.** The culling output grows by at most two slots per plant and part in the main view, and one in a cascade. The versions of a part share its slots, one after the other: a pass counts them before another writes them.
  Their indirect draws need a first instance other than zero. Metal always has it, and Vulkan through `drawIndirectFirstInstance`, which the backend enables; T005 checks it on the RX 7900 XTX.

The scene format, the import sidecar, the render graph and the RHI interface do not change.

## Order

1. T001 makes the versions and T002 keeps them. T003 draws them: from here the gain is visible.
2. T004 sets the limits with measurements and the human's eye, on the Mac.
3. T005 on the Windows PC. 0049:T011 ends with M48, before this milestone starts (D4).
4. T005a on the Mac again: its references of the three scenes, with the plants that both hosts share since T005.
5. T006 converges.

## Risks

- **Thin foliage or a changed outline.** T001 renders each version beside the original at the distance where it is used.
- **Slow generation.** The five models hold about 2.7 million triangles in all. It runs on workers and once per machine.
- **References.** The image of three scenes changes. T004 renewed the Mac ones, T005 the Windows ones, and T005a the Mac ones again with the plants that both hosts share.

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro. The six scenes without plants change no pixel; the three others are compared with the approved Mac references once T004 made them.
- **G.** The nine cases on Windows ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **P.** State checks.

## Human demo

On the Mac, a Release editor on the vegetation scene. In the Renderer tab, move towards and away from the trees: the frame rate stays near that of the display and no plant jumps.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/vegetation_scene.json
```

## Convergence (T006)

The code of M50 was read against R1 to R7, this plan and ADR-0053. No code changed in T006.

| Requirement | Evidence |
| --- | --- |
| R1, R6 | T001 and T002: made without an action, on workers, once per machine; the project's files do not change |
| R2, R4 | T001 to T004: images beside the originals, 60 steps from 5 to 45 m without a jump, accepted in motion by the human |
| R3 | T003: the shader and its C++ twin choose the same version for 6,000 plants in five views |
| R5 | T004, T005a: 3.3, 5.9 and 7.1 ms at 2462x1184 (goal 8.33 ms); T005: 0.8 to 2.3 ms on the RX 7900 XTX |
| R7 | T004, T005, T005a: the six other scenes keep every pixel, and `golden compare` passes on both hosts |

Differences and limits:

- **More than planned:** T005a, and an overlay port of meshoptimizer that must follow vcpkg's.
- **Not timed:** Medium and Ultra. Ultra draws finer versions and may miss the goal on the M2 Pro.
- **Small image variation on a Mac:** its limit was widened with the human's approval (KI-0029). Its cause is not proven.
- **Tangents** still differ slightly between the hosts (research.md, "On Windows (T005)"), which no image limit sees.
- **The cache only grows:** nothing deletes the files of an older algorithm or of a plant that is gone, about 60 MB for the Sandbox. The folder can be deleted at any time.
