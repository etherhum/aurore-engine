# Spec: 0052 - Volumetric clouds and weather (M36 / Phase 17e-clouds)

Status: APPROVED (2026-12-26)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-26):** "M36", the row that [ROADMAP](../../../ROADMAP.md) holds as "Volumetric clouds lit by the sky and sun."
- **Restated:** a scene can have volumetric clouds made as in Red Dead Redemption 2, seen from the ground or from inside, that take the light of the sun and sky, shade the ground and change with the weather.
- **Research:** [research.md](research.md); planner slices: none.
- **Out of scope:** rain, snow and lightning, a night sky, a painted cloud map, clouds as objects placed by hand, voxel clouds, water reflections, clouds without the computed sky, a second Metal queue, particles (M37) and the reference scene (M25).

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | What are the clouds made of? | (a) a layer computed from noise; (b) voxel clouds; (c) a flat moving image. After the first answer: (d) as Rockstar does, a computed layer in one system with the fog; (e) the same, with voxel clouds reserved for later; (f) voxel clouds now | First (a), then (d) | "The main inspiration is the rockstar rage engine, i don't know if they are using layer from noise or voxel clouds or another technique, i'll let you get back to me, i need the most realistic thing, even if it takes a lot of time", then "Rockstar's way (Recommended)" (2026-12-26) |
| D2 | From where must they look their best? | (a) the ground, at quarter resolution; (b) also inside, at half resolution with more steps | (a) | "Also inside them" (2026-12-26) |
| D3 | What do their shadows touch? | (a) surfaces and fog; (b) surfaces; (c) nothing | (a): light shafts below clouds come with it | "Surfaces and fog (Recommended)" (2026-12-26) |
| D4 | Do they change the light of the sky? | (a) yes, refreshed as they move; (b) only when a setting changes; (c) no | (a): a covered sky then darkens and greys the scene | "Yes, as they move (Recommended)" (2026-12-26) |
| D5 | How are they controlled? | (a) settings in the Inspector; (b) also a painted map; (c) also weather over time | (a) | "Settings and weather" (2026-12-26) |
| D5a | How does the weather change? | (a) editable states and an optional sequence in Play; (b) states changed by hand; (c) by chance | (a) | "States and a sequence (Recommended)" (2026-12-26) |
| D5b | What does a state change? | (a) clouds, fog and wind; (b) clouds only | (a) | "Clouds, fog and wind (Recommended)" (2026-12-26) |
| D6 | How are they saved? | (a) scene version 7; (b) an optional key in version 6 | (a): an older build refuses the file instead of losing the clouds | "Scene version 7 (Recommended)" (2026-12-26) |
| D7 | What changes in the RHI? | (a) a repeating sampler and 8-bit 3D images; (b) the sampler only; (c) nothing | (a): half the memory to read | "Sampler and 8-bit 3D (Recommended)" (2026-12-26) |
| D8 | Which time on the M2 Pro (High, 2462x1184)? | (a) clouds at most 2 ms and the new scene under 8.33 ms; (b) every scene under 8.33 ms with clouds; (c) no goal | (a) | "No goal for now, we will see later about it if we get any important framerate drop" (2026-12-26) |

### Bundle

- **ADR:** [0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md) (ACCEPTED 2026-12-26).
- **Milestone:** M36, one feature 0052-volumetric-clouds (F5201). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0052:T001.
- **Still needs the human:** the look and the frame times in T010, the Windows PC in T011.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Clouds.** A scene with the computed sky can have two layers of clouds with depth, from a few cumulus to a covered sky, and thin clouds high above. They drift with the wind.
- **R2. Light.** Clouds take the colour of the sun and sky at every sun height, have bright edges towards the sun and dark undersides, and fade into the haze at the horizon.
- **R3. Place in the scene.** Terrain and objects hide clouds with clean edges, and fog lies in front of them. The camera can enter, cross and leave a cloud without a break, and the inside keeps its shape, light and shadows.
- **R4. Stable.** At rest nothing flickers. A turn or a move leaves no visible trail.
- **R5. Shadows.** Clouds darken the sun on surfaces and in the fog, and these shadows move with them.
- **R6. Sky light.** Ambient light and reflections follow the clouds without a visible jump.
- **R7. Settings.** Clouds can be edited with undo, saved and loaded. Play and Stop keep them.
- **R8. Weather.** Five ready states can be edited, renamed, added and removed. In Play a sequence moves smoothly between them, and clouds, fog, wind and plants change without a jump. The same clock gives the same weather.
- **R9. Time.** Each quality level has its own cost. The times on both hosts are recorded and shown to the human; there is no goal yet.
- **R10. Nothing lost.** Scenes without clouds keep their image, on both hosts, with clean Vulkan and Metal validation.
