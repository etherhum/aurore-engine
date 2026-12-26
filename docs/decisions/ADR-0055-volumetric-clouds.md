# ADR-0055: Volumetric clouds

Status: PROPOSED (2026-12-26)

- **Research:** [0052 research](../../.specify/specs/0052-volumetric-clouds/research.md).
- **Decision batch:** [0052 spec](../../.specify/specs/0052-volumetric-clouds/spec.md#decisions), D1 to D8.
- **Extends:** [ADR-0033](ADR-0033-physical-sky-atmosphere.md) section 4 (sky light), [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) sections 2 and 4 (post pass, sun in the fog), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version), [ADR-0043](ADR-0043-backend-neutral-rhi.md) (sampler, image format).

## Context

M32 to M35 gave the scene a physical sky, fog, terrain and plants. The sky itself is empty. M36 is the fifth stage of ADR-0032, deferred on 2026-12-11 and resumed by the human on 2026-12-26.

## Problem

How does the engine draw clouds that move, take the light of the sun and sky and shade the ground, on both hosts and inside the frame time?

## Options

- **Clouds:** a layer computed from noise; voxel clouds; a flat moving image.
- **Views:** tuned for the ground, or equal quality inside the clouds.
- **Shadows:** on surfaces and in the fog; on surfaces only; none.
- **Sky light:** refreshed as clouds move; on a change of settings; without clouds.
- **Control:** settings; a painted map as well; weather that changes over time.
- **Storage:** scene version 7; an optional key in version 6.
- **RHI:** a repeating sampler and 8-bit 3D images; the sampler only; no change.

## Decision (proposed)

1. **A layer computed from noise.** Clouds fill a shell around the planet. Two tiling 3D noises and a map of coverage give the density. The GPU computes them once from integer hashes: no asset and no dependency.
2. **Few pixels per frame.** A compute pass marches the layer at quarter resolution, stops at the scene's depth, and later frames fill in the rest, moved by the clouds' own depth. The views from the ground set the quality. A camera inside or above the layer works, with softer detail.
3. **Light.** The sun through the atmosphere, a march towards it, two phase lobes, an approximation of multiple scattering, and the sky from above and the ground from below. Clouds are drawn over the sky and before the haze, fog, exposure and ACES.
4. **Shadows.** A map around the camera holds how much sun passes the clouds. Lit surfaces and the fog multiply the sun by it.
5. **Sky light.** The source cube of the sky includes the clouds. While they move it is rebuilt at a steady rate, in slices.
6. **Settings.** An optional `clouds` entry of the scene holds coverage, type, density, altitude, thickness, scale and seed. The scene's wind moves the clouds. Scene version 7; the migration from 6 changes nothing else.
7. **RHI.** `StaticSampler::LinearRepeat`, and `R8G8B8A8_UNORM` in `create_sampled_image` for sampled and storage use, on Vulkan and Metal.
8. **One module.** `CloudFeature` in `scene_renderer`, settings in `world`, their C++ reference in `lighting`, and a `clouds` group in the quality profile.

## Consequences

- A scene without clouds keeps its image and its cost.
- The lit shaders and the fog read one more image and one more record.
- An older build refuses a version 7 scene.
- `foliage` has 0.8 ms left on the M2 Pro: clouds above that view would miss 120 frames per second.

## Rejected alternatives

Filled in with the answers.

## Future reconsideration criteria

- Flight through clouds becomes part of a game: voxel clouds.
- Weather, rain or storms become a goal.
- The clouds miss their time on the M2 Pro after T007.
