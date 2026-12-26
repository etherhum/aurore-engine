# ADR-0053: Automatic simplified versions of plants

Status: ACCEPTED (2026-12-24)

- **Research:** [0050 research](../../.specify/specs/0050-vegetation-lod/research.md).
- **Decision batch:** [0050 spec](../../.specify/specs/0050-vegetation-lod/spec.md#decisions), D1 to D3, answered by the human on 2026-12-24 and recorded there verbatim.
- **Amends:** [ADR-0037](ADR-0037-vegetation-gpu-driven-foliage.md) sections 1 and 3 (one mesh per plant, no cross-fade). **Extends:** [ADR-0002](ADR-0002-build-and-dependencies.md) (one dependency), [ADR-0045](ADR-0045-jobs-physics-scale-asset-residency.md) Decision 4 (a cache of derived meshes).

## Context

The three vegetation scenes take 28 to 50 ms on the M2 Pro against a goal of 8.33 ms. Each plant is drawn with all its triangles in the main view and in every shadow cascade; one small tree has two million.
With a tenth of the triangles, the frame takes 7.7 ms.

## Problem

How does the engine draw fewer triangles for plants that are far away or in a shadow map, without visible loss and without work by the user?

## Options

- **Source of the versions:** meshoptimizer and leaf thinning, for plants; the same for every model; our own code only; models made by hand.
- **Storage:** a cache on the machine; computed at each opening; files in the project.
- **Change of version:** a dithered cross-fade; a direct change.

## Decision

1. **Automatic versions for plants.** The engine makes up to three simplified versions of each part of a plant. meshoptimizer (MIT, through vcpkg, private to `assets`) simplifies surfaces.
   Foliage made of separate leaves also loses a stable share of them, and the others grow so that the total area stays.
2. **A cache on the machine.** Versions are computed once on a worker and kept in the user's cache folder, outside the project and Git. The file format is internal and carries its version: a mismatch means computing again, never a migration.
3. **Chosen on the GPU, per plant and view.** The culling pass takes the coarsest version whose error stays under a limit: in pixels for the main view, in shadow map texels for a cascade. The quality level holds the limits.
4. **Dithered cross-fade in the main view.** Near a limit a plant is drawn in two versions with opposite dither patterns. Shadows change directly unless a jump shows.

## Consequences

- The cost of a plant follows its size on screen and no longer that of its source file. This helps both hosts.
- The images of `grass`, `grass_low` and `foliage` change, so the references of both hosts are made again and approved by the human.
- Meshes take more memory: the added indices and leaves, within the residency budget.
- The first opening of a scene draws the original plants until their versions are ready.
- Both hosts make the same versions. An overlay port compiles meshoptimizer without fused multiply-adds on the Mac, as the project compiles its own code
  (amendment of 2026-12-26, approved by the human in 0050:T005). It must follow vcpkg's port when the baseline moves.

## Rejected alternatives

- Every model now: scenes without plants already meet the goal. The same code can serve them later.
- No library: more work for worse trunks.
- Models made by hand: the present plants have none, and every import would need them.
- Computing at each opening: a repeated wait, long in Debug. Files in the project: a larger repository and a format to keep compatible.
- Caching or slowing the shadow cascades: complex with wind, and it leaves the main view slow. Impostors: not needed at these distances.

## Future reconsideration criteria

- The three scenes still miss the goal after 0050:T004.
- A scene without plants misses it because of its triangles.
- Forests seen beyond the range of the shadows, where impostors or a virtual geometry system would pay.
