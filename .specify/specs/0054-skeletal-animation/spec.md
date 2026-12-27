# Spec: 0054 - Skeletal animation (M51 / Phase 14a-animation)

Status: DRAFT (2026-12-28), waits for the decision batch

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-28):** "Skeletal animation: in Play, the character is an animated model instead of the grey boxes. It idles, walks and runs, blends smoothly between them with its real speed, and has a simple jump and fall."
- **Scope (human, verbatim):**
  - "Import a skinned glTF model with its skeleton and animation clips through the existing asset pipeline."
  - "Sample and blend clips, and choose them from the character controller's state (speed, on the ground or in the air)."
  - "Skinned meshes work with everything the scene already has: sun shadows, wet surfaces, the map from above, fog, picking and culling with correct bounds."
  - "The feet should not visibly slide at walking and running speed."
  - "In the editor: assign the model and its clips, preview a clip, undo, save and load. Play and Stop keep the authored state."
  - "One committed character with a licence that allows redistribution in a public MIT repository (CC0 preferred), used in particle_scene and the character course."
  - "Works on Windows (Vulkan) and macOS (Metal), with golden cases at a fixed clock and clean validation on both. Scenes without skinned meshes keep their image and cost."
- **Order (human, verbatim):** "This puts Phase 14 before M25 and M23, so amend the order of ADR-0032. Record frame times on both hosts, with no frame time goal for now. Prefer small tasks that show something on screen early."
- **Restated:** the character of a scene is a skinned model whose movement on screen follows what the character controller really does.
- **Research:** [research.md](research.md); planner slices: none.
- **Out of scope (human):** "inverse kinematics, ragdolls, an animation graph editor, root motion, facial animation, morph targets, retargeting between skeletons, crowds."

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | Which character is committed? | (a) the mannequin of Quaternius's Universal Animation Library; (b) a textured human of his Universal Base Characters with the clips of the library; (c) a small KayKit adventurer | (a): CC0, one file of 4 MB, 1.83 m high, every clip we need | pending |
| D2 | How does the player walk and run? | (a) walk, and run while Shift is held; (b) run, and walk while Shift is held; (c) one speed on the keyboard, both with a stick | (a) | pending |
| D3 | How does the character reach its speed? | (a) with an acceleration, a new value of the controller; (b) at once, as now, and only the picture blends | (a): with (b) the feet slide at each start and stop | pending |
| D4 | Which code samples and blends? | (a) our own small module `engine/animation`; (b) the library ozz-animation | (a): the need is small and ozz has no vcpkg port | pending |
| D5 | What does an imported character become in the scene? | (a) one entity with an `Animator`, its bones inside the asset; (b) one entity for each bone | (a) | pending |
| D6 | Where are the vertices moved? | (a) once per frame in a compute pass, into buffers that every pass draws; (b) in the vertex stage of every pass | (a) | pending |
| D7 | How are the new values saved? | (a) scene version 9 with a migration; (b) optional keys in version 8 | (a) | pending |

### Bundle (proposed)

- **ADR:** [0057](../../../docs/decisions/ADR-0057-skeletal-animation.md) (PROPOSED).
- **Milestone:** M51, one feature 0054-skeletal-animation (F5401). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0054:T001.
- **Still needs the human:** the look, the references and the frame times in T008, the Windows PC in T009.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Import.** A glTF file with a skin and animations imports like any other model, with its skeleton, weights and named clips. What the engine does not support is refused or reported with its cause. Static models import as before.
- **R2. Animated body.** In Play the character idles, walks and runs. The picture blends by its real speed and changes without a jump.
- **R3. Jump and fall.** It takes off, stays in the air and lands. Walking off a ledge shows the fall. Small steps do not.
- **R4. Feet.** At walking and running speed a foot on the ground stays where it is, as far as the eye can see.
- **R5. Place in the scene.** The moved surface, not the rest pose, casts the shadow, gets wet, stands in the map from above, takes fog, is picked and is culled.
- **R6. Editor.** The model and its clips are assigned in the Inspector, and a clip can be previewed. Undo, save, load, Play and Stop keep the authored state.
- **R7. Repeatable.** The same clock and the same input give the same poses.
- **R8. Content.** One committed character with its licence, in `particle_scene.json` and `character_course.json`.
- **R9. Time.** Frame times on both hosts are recorded and shown to the human, without a goal.
- **R10. Nothing lost.** Scenes without a skinned mesh keep their image and cost, on both hosts, with clean Vulkan and Metal validation.
