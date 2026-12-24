# Spec: 0050 - Simplified plants for distance and shadows (M50 / Phase 17d-lod)

Status: APPROVED (2026-12-24)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-24):** "Oui, prépare-le", to the question "Je prépare l'objectif « ombres de la végétation » avec ces choix ?"
- **Restated:** the three vegetation scenes hold 120 frames per second on the M2 Pro at High and full density, and their image stays as rich.
- **Research:** [research.md](research.md); planner slices: none. It found that the cost is the triangles of the plants, in the shadows and in the main view, not the shadows themselves.
- **Out of scope:** simplified versions of other models, impostors, cached or less frequent shadow cascades, a virtual geometry system like Nanite, new plants.

### Decisions

The questions were asked in French; the options are summarized here.

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | How are simplified versions made? | (a) Automatically, for plants: meshoptimizer (MIT, a new dependency) for trunks and stems, fewer but larger leaves for foliage; (b) the same for every model; (c) automatically without a library; (d) by hand | (a): scenes without plants already hold 120 frames per second | "Auto, plantes (Recommended)" (2026-12-24) |
| D2 | Where are they kept? | (a) In a cache on the machine, outside the project and Git, which can be deleted; it is a small internal file format; (b) computed at each opening; (c) in the project | (a): computed once, and no format to keep compatible | "Cache sur la machine (Recommended)" (2026-12-24) |
| D3 | How does a plant change version? | (a) A dithered cross-fade over a short distance; (b) a direct change | (a): the change is hardly visible | "Fondu tramé (Recommended)" (2026-12-24) |
| D4 | Order with M48, which waits for the Windows PC? | (a) Vegetation first, then one session on the PC for both; (b) the PC first | (a): the Mac work does not wait, and 0049:T011 can run on the revision before this milestone | "on va continuer de bosser dans l'ordre, je termine m48 sur le pc windows et ensuite on fera m49 etc" (2026-12-24): milestones run in the order of their numbers. Then "vu que M49 existe plus c'est logique de la remplacer par M50" (2026-12-24): the editor UI is M49 and this milestone M50 |

### Bundle

- **ADR:** [0053](../../../docs/decisions/ADR-0053-plant-levels-of-detail.md) (ACCEPTED 2026-12-24).
- **Milestone:** M50, one feature 0050-vegetation-lod (F5001). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0050:T001, after M48 and M49 (D4). Until then its row in the execution index is DRAFT, so that nothing starts it.
- **Still needs the human:** a look at the plants in T003 and T004, the Windows PC and the approval of the new reference images in T005.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Automatic.** An imported plant gets its simplified versions without any action by the user. The project's files do not change.
- **R2. Faithful.** A simplified plant keeps its outline and the density of its foliage at the distance where it is used, and its wind.
- **R3. The right version.** Each plant uses the version that its size on screen needs, and in each shadow cascade the one that the shadow map can show.
- **R4. No visible jump.** In the main view, versions change through a dithered cross-fade.
- **R5. Fast.** `grass`, `grass_low` and `foliage` take at most 8.33 ms of GPU time at 2462x1184 on the M2 Pro (`grass_low` at Low, the others at High). A miss is named with its cost.
- **R6. Once.** The versions are computed in the background, kept in a cache on the machine and computed again when the model, the settings or the algorithm change. A missing or damaged cache is never an error.
- **R7. Both hosts.** The six scenes without plants keep every pixel. The three others get new references on both hosts, which the human approves.

## Acceptance

The three scenes meet R5, the human accepts their image in motion, and the nine golden cases pass on both hosts with the approved references.

Constraints: [ADR-0037](../../../docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md), [ADR-0044](../../../docs/decisions/ADR-0044-graph-frame-pipeline.md),
[ADR-0045](../../../docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md), [ADR-0052](../../../docs/decisions/ADR-0052-mac-editor-and-image-parity.md).
