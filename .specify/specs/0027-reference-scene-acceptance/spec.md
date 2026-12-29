# Spec: 0027 - The nature reference scene (M25 / Phase 12f-reference)

Status: APPROVED (2026-12-29)

- **Objective, research and decisions:** the batch of [0055](../0055-time-of-day/spec.md#objective-and-decision-batch), D3 and D5 to D8. Its execution rule applies.
- **Restated:** a forest valley with a camp and a viewpoint, saved in the Sandbox, to walk through by day, at night and in a storm.
- **Out of scope:** water, sound, goals or enemies, streaming, colliders of a model's shape on things that move.

## Requirements

- **R1. Place.** A path leads from a fir forest past boulders and fallen trunks to a clearing with a fire pit and lanterns, then up to a rocky viewpoint over the valley. A dry hollow keeps room for a later lake.
- **R2. Walk.** The character walks the whole path and can explore beside it, without falling through, hanging in the air or getting stuck.
- **R3. Shape.** A static entity can collide with the shape of its own model. It is chosen in the editor, shown as an outline, and saved in scene version 13.
- **R4. Day, night and storm.** A day passes in Play and a storm comes and goes. Sky, clouds, fog, rain, wet ground, plants, leaves, fire, lanterns and the character play together.
- **R5. Speed.** At 1920x1080 and High on the M2 Pro no point on the path takes more than 16.7 ms of GPU time, by day, at night and in the storm.
- **R6. References.** Import, place, edit, save, exit, start again and reload keep meshes, materials, textures, lights, colliders and all settings (F2702).
- **R7. Files.** Every model has its source, authors, size and licence recorded.
- **R8. Golden cases.** The forest, the camp at night and the storm at the viewpoint each have a case on both hosts.
- **R9. Nothing lost.** The earlier scenes keep their image, or a change by the cheaper plants is shown to the human first, with clean Vulkan and Metal validation.
