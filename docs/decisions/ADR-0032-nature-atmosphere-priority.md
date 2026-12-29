# ADR-0032: The nature and atmosphere block after M31

Status: ACCEPTED (2026-12-05) — product priority and scope only; every unchosen implementation architecture remains gated in each stage's first task.
Approval evidence: the human's answers at 0034:T005 on 2026-12-05. Asked which stage follows M31 (M23 spotlights, M25 reference scene or Phase 14 animation), they answered: "I think what i want right now would be to have a realistic atmosphere with nature type of scene. With a real skybox; sun, clouds (i would love something volumetric like rockstar recently did but i don't know if it is best to do first), realistic dirt, plants, particles with volumetric atmosphere etc. That would be my new big goal before going deeper etc. Ill let you see if it is great to see / plan / if you could merge / reuse those remaining milestones etc". Offered an ordered block and a disposition of the deferred milestones, they chose "Sky first, clouds 5th (Recommended)" and "Merge M25, defer M23 (Recommended)". Recorded by [0034:T005](../../.specify/specs/0034-character-polish/tasks.md).
Amends: [ADR-0024](ADR-0024-playable-character-priority.md) (M23 and M25 resumed after M30) and [ADR-0016](ADR-0016-scene-authoring-priority.md) item 1 for the remaining order; it pulls parts of ROADMAP Phases 16 (particles) and 17 (volumetrics) forward as a bounded block. [ROADMAP](../../ROADMAP.md) owns the revised ordering; [MILESTONES](../../MILESTONES.md) owns the work-item mapping.

## Context

After M31 a person walks a character with a visible body through a starter scene lit by one sun, point lights and a fixed HDR image environment (ADR-0023), with opaque static meshes only. The remaining reserved stages were M23 (spotlights) and M25 (the reference-scene capstone), with Phase 14 animation next on the roadmap. The human now wants a realistic outdoor nature scene: a real sky and sun, volumetric clouds, realistic ground, plants, particles and volumetric atmosphere.

## Problem

Order the work so that each stage is a reviewable milestone with its own research and approval gate, the volumetric effects reuse what the earlier stages build (the sky's lookup data, a temporal filter, an HDR target), and the deferred milestones are reused rather than left stale.

## Options

- Order A: sky and sun, volumetric fog, terrain, vegetation, volumetric clouds, particles, then the nature reference scene (offered as recommended).
- Order B: sky, fog, clouds early, then terrain, vegetation, particles, capstone (faster to the clouds, more risk building them before their infrastructure settles).
- Order C: ground first (terrain, vegetation), then the atmosphere.
- For M23/M25: merge M25 as the block's capstone and defer M23 (recommended); spotlights first; or keep both as they were.

## Decision

1. The nature and atmosphere block runs after M31, in this order (Order A): **M32** physical sky and sun with aerial perspective (feature 0035, Phase 17a-sky); **M33** volumetric fog and light shafts (Phase 17b-fog); **M34** terrain with layered dirt, grass and rock materials (Phase 17c-terrain); **M35** vegetation: alpha-tested foliage, instancing, wind and scattering (Phase 17d-vegetation); **M36** volumetric clouds (Phase 17e-clouds); **M37** GPU particles for the outdoor scene (Phase 16a-particles).
2. **M25** becomes the block's capstone: a persistent nature reference scene built with the block's features through import/place/edit/save/reload, keeping its reference-preservation acceptance (ADR-0016) and its reserved path `.specify/specs/0027-reference-scene-acceptance/`. It follows M37.
3. **M23** (spotlights, the DRAFT 0025 bundle) stays deferred until after the block; not needed outdoors.
4. Phase 14 animation and the rest of the roadmap keep their order after the block.
5. Each milestone's first task researches and obtains the human's approval of its design (renderer, public API, scene format, dependencies, new content and its licence); each milestone's last task prepares the next bundle, as before. Infrastructure the volumetric stages need (an HDR colour target and post passes, temporal filtering) is decided in the stage that first needs it, starting with M32's T000.

## Consequences

- MILESTONES gains M32 (0035, DRAFT) after M31; M33-M37 are reservations until their bundles are prepared; M25's scope and position change; M23 stays DRAFT and deferred.
- The roadmap's "terrain remains deferred" statements no longer hold for M34; full GI, ray tracing, cooking/streaming and broad hot reload stay deferred.
- Real outdoor content (terrain textures, plant models) will need licensed assets with recorded licences (CC0 recommended), approved per stage.
- Costs are unmeasured; each stage's T000 states its hypotheses and whether a measurement is approved.

## Rejected alternatives

- Order B (clouds third) and Order C (ground first), M23 before the block, and keeping M25 separate: offered, not chosen.
- Starting Phase 14 animation now: offered, not chosen.

## Future reconsideration criteria

Revisit the order if a stage's T000 finds a missing prerequisite better built first (for example an HDR target or temporal filtering for M33, or instancing before terrain), if performance on the reference hardware blocks a later stage, or when the human changes the goal.

## Amendment (2026-12-11, 0038:T006): the block pauses after M35

Human disposition 2026-12-11 (chat, after T005b's delivery): asked "Should I narrow T006 to closing M35 only and leave the next milestone open for your new objective?", answered "yes"; the human will prompt a new milestone/objective to take priority after M35 ends. M35 (vegetation) closes without preparing the M36 bundle. M36 volumetric clouds, M37 GPU particles and the M25 nature reference-scene capstone stay in this order as deferred work, not cancelled; the next milestone is the human's new objective, approved in its own first task, and this block resumes only when the human chooses it again. A draft M36 bundle is parked unpublished on a local branch.

## Amendment (2026-12-26): M36 resumes

The human asked for M36 by `/objective` after M50. Its design is [ADR-0055](ADR-0055-volumetric-clouds.md), which adds weather states to the clouds. M37 and M25 stay deferred, in this order.

## Amendment (2026-12-27): M37 resumes

The human asked for M37 by `/objective` after M36. Its design is [ADR-0056](ADR-0056-particles.md), which adds rain and snow to the weather. M25 stays deferred.

## Amendment (2026-12-28): Phase 14 comes before M25 and M23

The human asked for skeletal animation by `/objective` after M37: "This puts Phase 14 before M25 and M23, so amend the order of ADR-0032." Decision 4 no longer holds for its first milestone, M51, whose design is [ADR-0057](ADR-0057-skeletal-animation.md). M25 and M23 stay deferred and follow it when the human resumes them.

## Amendment (2026-12-28): M23 comes before M25

The human asked for spotlights by `/objective` after M51: "Resume M23 spotlights now, before M25". Decision 3 no longer holds. The design of M23 is [ADR-0058](ADR-0058-spotlights.md). M25 stays deferred.

## Amendment (2026-12-29): M25 resumes

The human chose M25 after M23: "Go with M25". Night, an adapting exposure, glowing lamps and a fire were missing for it, so M52 ([ADR-0059](ADR-0059-time-of-day.md)) and M53 ([ADR-0060](ADR-0060-glow-and-fire.md)) come first. The design of M25 is [ADR-0061](ADR-0061-nature-reference-scene.md).
