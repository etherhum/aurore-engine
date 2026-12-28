# Spec: 0025 - Spotlights (M23 / Phase 8c-spotlights)

Status: APPROVED (2026-12-28)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-28):** "Resume M23 spotlights now, before M25: cone lights I can place and edit in the editor, with soft edges, visible in the fog. Update the old 0025-spotlights draft to today's engine."
- **Restated:** a cone light can be created, aimed, edited and saved in the editor, lights what is inside its cone with a soft edge, and shows its beam in the fog.
- **Research:** [research.md](research.md); planner slices: none.
- **Replaces** the draft of 2026-12-01, whose tasks T000 to T005 never ran. Git keeps it. This batch does the work of its T000.
- **Out of scope:** shadows of point lights, light textures and IES profiles, area lights, lights read from glTF files, more than 63 lights beside the sun.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | Do spotlights cast shadows? | (a) yes, up to four at a time, on surfaces and in the fog; (b) not in this milestone | (a): without them a beam goes through walls, which the fog makes obvious | "Yes, up to four (Recommended)" (2026-12-28) |
| D2 | How is the soft edge set? | (a) an outer and an inner angle; (b) one angle and a softness in percent | (a): as in glTF, Unity and Filament | "Outer and inner angle (Recommended)" (2026-12-28) |
| D3 | What does the intensity mean? | (a) candela, as for point lights; (b) lumens, spread over the cone | (a): one unit for both, and a wider cone does not dim the middle | "Candela, like points (Recommended)" (2026-12-28) |
| D4 | How is the cone edited in the view? | (a) an outline of the selected light, numbers in the Inspector; (b) the same, with handles on the outline to drag | (a): handles are a new kind of tool and can follow | "Outline + Inspector (Recommended)" (2026-12-28) |
| D5 | Does each light have its own strength in the fog? | (a) yes, for spots and points, 1 by default; (b) no, the fog alone decides | (a): a beam can then stand out without thicker fog everywhere | "Yes, spots and points (Recommended)" (2026-12-28) |
| D6 | How are the new values saved? | (a) scene version 10 with a migration; (b) a new type in version 9 | (a): an older build refuses the file instead of losing its spots | "Scene version 10 (Recommended)" (2026-12-28) |

### Bundle

- **ADR:** [0058](../../../docs/decisions/ADR-0058-spotlights.md) (ACCEPTED 2026-12-28).
- **Milestone:** M23, one feature 0025-spotlights (F2501). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0025:T001.
- **Still needs the human:** the look, the references and the frame times in T006, the Windows PC in T007.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Author.** A spotlight is created from the menu, the Hierarchy and a command. It is moved and turned with the gizmos, and its colour, intensity, range, angles, shadow and fog strength are edited in the Inspector, with undo.
- **R2. See it in the editor.** Its marker shows where it is and where it points, and can be clicked. The selected light shows its cone.
- **R3. Save.** Save, load, duplicate, Play and Stop keep every value. Older scenes load unchanged. A broken value is reported with its cause.
- **R4. Light.** It lights only what is inside its cone and range, with a soft edge between the two angles, on every lit surface: meshes, terrain, plants, grass and characters.
- **R5. Fog.** Its beam is visible in the fog, with the same edge. Rain, snow and dust light up inside it and not beside it.
- **R6. Shadows.** Up to four spotlights at a time cast shadows on surfaces and in the fog. When more ask for one, the editor says which have none.
- **R7. Culling.** No cluster that a cone reaches is missed, and a narrow cone does not fill the clusters of its whole range. Lights over a limit are reported.
- **R8. Content.** One committed night scene with fog shows a narrow beam, a wide soft light and a shadow, with golden cases.
- **R9. Time.** Frame times on both hosts are recorded and shown to the human, without a goal.
- **R10. Nothing lost.** Scenes without a spotlight keep their image and cost on both hosts, with clean Vulkan and Metal validation.
