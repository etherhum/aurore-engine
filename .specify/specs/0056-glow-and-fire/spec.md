# Spec: 0056 - Glow and fire (M53 / Phase 16b-fire)

Status: APPROVED (2026-12-29)

- **Objective, research and decisions:** the batch of [0055](../0055-time-of-day/spec.md#objective-and-decision-batch), D4. Its execution rule applies.
- **Restated:** a lantern looks lit, and a campfire burns, flickers and throws sparks.
- **Out of scope:** surfaces that light others by themselves (a light is placed beside them), fire that spreads or burns things, heat haze, shadows of point lights, lens flares.

## Requirements

- **R1. Glow.** A material has a glow colour, a strength in physical units and a texture for it. It is edited in the editor, with undo, and shows in thumbnails and previews.
- **R2. Files.** Material format 2 keeps the new values. Files of version 1 load unchanged.
- **R3. Halo.** Bright places get a soft halo. Its strength belongs to the scene, and it does not flicker when the camera moves.
- **R4. Fire.** A `Fire` component shows flames, embers and smoke of a set size. They follow the wind, stand in fog and behind surfaces correctly, and light up at night.
- **R5. Flicker.** A light on the same entity flickers with the fire, the same way in every run.
- **R6. Save.** Scene version 12 keeps the fire and the halo. Older scenes load without either.
- **R7. Rain.** A fire burns lower in rain, by an amount the scene sets, and never leaves the ground wet under its flames.
- **R8. Content.** One night scene shows a camp with a fire and lanterns, with golden cases.
- **R9. Time.** Frame times on both hosts are recorded and shown to the human.
- **R10. Nothing lost.** Scenes without a glow, a halo or a fire keep their image and cost, with clean Vulkan and Metal validation.
