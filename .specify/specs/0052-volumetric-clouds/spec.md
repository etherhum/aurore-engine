# Spec: 0052 - Volumetric clouds (M36 / Phase 17e-clouds)

Status: DRAFT (2026-12-26)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-26):** "M36", the row that [ROADMAP](../../../ROADMAP.md) holds as "Volumetric clouds lit by the sky and sun."
- **Restated:** a scene can have a sky with volumetric clouds that drift with the wind, take the light of the sun and sky, and shade the ground.
- **Research:** [research.md](research.md); planner slices: none.
- **Out of scope:** rain, snow, lightning and storms, weather over time, a night sky, thin clouds at high altitude, clouds as objects placed by hand, clouds without the computed sky, a second Metal queue, particles (M37) and the reference scene (M25).

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | What are the clouds made of? | (a) a layer computed from noise; (b) voxel clouds; (c) a flat moving image | (a): Horizon and Unreal use it, and it needs no asset | pending |
| D2 | From where must they look their best? | (a) the ground, traced at quarter resolution and completed over frames; (b) also inside, at half resolution | (a): (b) costs several times more | pending |
| D3 | What do their shadows touch? | (a) surfaces and fog; (b) surfaces; (c) nothing | (a): light shafts below clouds come with it | pending |
| D4 | Do they change the light of the sky? | (a) yes, refreshed as they move; (b) only when a setting changes; (c) no | (a): a covered sky then darkens and greys the scene | pending |
| D5 | How are they controlled? | (a) settings in the Inspector; (b) also a painted map; (c) also weather over time | (a) | pending |
| D6 | How are they saved? | (a) scene version 7; (b) an optional key in version 6 | (a): an older build refuses the file instead of losing the clouds | pending |
| D7 | What changes in the RHI? | (a) a repeating sampler and 8-bit 3D images; (b) the sampler only; (c) nothing | (a): half the memory to read | pending |
| D8 | Which time on the M2 Pro (High, 2462x1184)? | (a) clouds at most 2 ms and the new scene under 8.33 ms; (b) every scene under 8.33 ms with clouds, so 0.8 ms; (c) no goal | (a) | pending |

### Bundle

- **ADR:** [0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md) (PROPOSED).
- **Milestone:** M36, one feature 0052-volumetric-clouds (F5201). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0052:T001.
- **Still needs the human:** the look in T007, the Windows PC in T008.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Clouds.** A scene with the computed sky can have a cloud layer with depth, from a few cumulus to a covered sky. It drifts with the scene's wind.
- **R2. Light.** Clouds take the colour of the sun and sky at every sun height, have bright edges towards the sun, and fade into the haze at the horizon.
- **R3. Place in the scene.** Terrain and objects hide clouds with clean edges. Fog lies in front of them. The camera can enter and leave the layer without a break in the image.
- **R4. Stable.** At rest nothing flickers. A turn or a move leaves no visible trail.
- **R5. Shadows.** Clouds darken the sun on surfaces and in the fog, and these shadows move with them.
- **R6. Sky light.** Ambient light and reflections follow the clouds without a visible jump.
- **R7. Settings.** Coverage, type, density, altitude, thickness, scale and seed can be edited with undo, saved and loaded. Play and Stop keep them.
- **R8. Time.** The goal of D8 on the M2 Pro. Each quality level has its own cost.
- **R9. Nothing lost.** Scenes without clouds keep their image, on both hosts, with clean Vulkan and Metal validation.
