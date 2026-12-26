# ADR-0055: Volumetric clouds and weather

Status: ACCEPTED (2026-12-26)

- **Research:** [0052 research](../../.specify/specs/0052-volumetric-clouds/research.md).
- **Decision batch:** [0052 spec](../../.specify/specs/0052-volumetric-clouds/spec.md#decisions), D1 to D8, answered by the human on 2026-12-26 and recorded there verbatim.
- **Amends:** [ADR-0032](ADR-0032-nature-atmosphere-priority.md) (M36 resumes).
- **Extends:** [ADR-0033](ADR-0033-physical-sky-atmosphere.md) section 4 (sky light), [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) sections 2 and 4 (post pass, sun in the fog), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version), [ADR-0043](ADR-0043-backend-neutral-rhi.md) (sampler, image format).

## Context

M32 to M35 gave the scene a physical sky, fog, terrain and plants. The sky itself is empty. M36 is the fifth stage of ADR-0032, deferred on 2026-12-11 and resumed by the human on 2026-12-26.

## Problem

How does the engine draw clouds that move, take the light of the sun and sky, shade the ground and follow the weather, on both hosts?

## Options

- **Clouds:** a layer computed from maps and noise, one system with the fog, as in Red Dead Redemption 2; voxel clouds; a flat moving image.
- **Views:** tuned for the ground, or equal quality inside the clouds.
- **Shadows:** on surfaces and in the fog; on surfaces only; none.
- **Sky light:** refreshed as clouds move; on a change of settings; without clouds.
- **Control:** settings; a painted map as well; weather that changes over time (by a sequence, by hand or by chance).
- **Storage:** scene version 7; an optional key in version 6.
- **RHI:** a repeating sampler and 8-bit 3D images; the sampler only; no change.

## Decision

1. **A computed layer, one system with the fog.** A map seen from above places two layers of clouds, a profile over the height gives their kind, and tiling 3D noise carves them. The GPU computes maps and noise from integer hashes: no asset and no dependency.
   Thin clouds at 8 km are one flat layer with the same light.
2. **Near and far.** Up to the volumetric distance, the fog's volume also holds the clouds, so a camera inside one sees them with shadows and local lights. Beyond it a compute pass marches to the scene's depth.
3. **Half resolution, completed over frames.** At High and Ultra every half-resolution pixel is marched each frame; Low and Medium march 1 in 4 and take the others from the last frame. The clouds' own depth and the wind move the history.
4. **Light.** The sun through the atmosphere, density towards the sun, two octaves of phase for multiple scattering, a floor for light scattered back, the sky from above and the ground from below. Haze is applied once at the weighted depth.
   Clouds are drawn over the sky and before the near volume, exposure and ACES.
5. **Shadows.** A map from the sun holds the depth of the clouds weighted by transmittance. Lit surfaces, the volume and the march use it.
6. **Sky light.** The source cube of the sky includes the clouds, by a simpler march. While they move it is rebuilt at a steady rate, in slices.
7. **Weather.** A state sets clouds, fog and wind together. The scene holds an editable list of states, the current one, and an optional sequence that Play follows with smooth transitions. Clear, few clouds, scattered, overcast and stormy sky are ready to use.
   No rain, snow or lightning.
8. **Scene version 7.** Optional entries `clouds` and `weather`. The migration from 6 changes nothing else.
9. **RHI.** `StaticSampler::LinearRepeat`, and `R8G8B8A8_UNORM` in `create_sampled_image` for sampled and storage use, on Vulkan and Metal.
10. **One module.** `CloudFeature` in `scene_renderer`, settings and weather in `world`, their C++ reference in `lighting`, and a `clouds` group in the quality profile.

## Consequences

- A scene without clouds keeps its image and its cost.
- The lit shaders and the fog read one more image and one more record.
- A scene with clouds uses the near volume even without fog.
- An older build refuses a version 7 scene.
- No time goal yet (D8). `foliage` has 0.8 ms left before 8.33 ms on the M2 Pro, so clouds above that view will probably miss 120 frames per second. T010 reports the times to the human.

## Rejected alternatives

- Voxel clouds: best in close flight, but their shapes come from fluid simulations that the project does not have.
- A flat image: no depth and no shadow of its own. It serves only the thin high clouds.
- Weather by chance: harder to direct and to repeat in tests. A painted map: more tools for less than the states give.
- An optional key in version 6: an older build would drop the clouds without a word.

## Future reconsideration criteria

- Flight around single clouds becomes part of a game: voxel clouds.
- M37 brings particles: rain, snow and rain fog in the weather states. Storms become a goal: lightning.
- Frame times drop in an important way (the human's words in D8): set a goal, then march fewer rays at High.
