# ADR-0059: Time of day, night and adaptive exposure

Status: ACCEPTED (2026-12-29)

- **Research:** [0055 research](../../.specify/specs/0055-time-of-day/research.md).
- **Decision batch:** [0055 spec](../../.specify/specs/0055-time-of-day/spec.md#decisions), D1 and D2, answered by the human on 2026-12-29 and recorded there verbatim.
- **Amends:** [ADR-0033](ADR-0033-physical-sky-atmosphere.md) (its "no time-of-day control", "no night sky" and "automatic exposure stays a non-goal"), [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) (the exposure can change from frame to frame), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version 11).

## Context

The nature scene is to be walked by day, at night and in a storm. The sun stands still, nothing lights a night, and one exposure per scene cannot serve noon and moonlight.

## Problem

How does time move the sun, what lights the night, and how does the image stay readable across a range of a million to one?

## Options

- **Day and night:** a moving time of day, two saved scenes, or no night.
- **Exposure:** measured from the image, set by the hour, or fixed.

## Decision

1. **An optional time of day in the scene**, beside the sky and the weather. It passes on the clock of Play, and Stop brings back the authored hour.
2. **The first directional light stays the sun.** With a clock its direction comes from the hour, and its colour and strength stay authored.
3. **The moon takes over the same light slot** and shadow cascades at dusk, when neither gives visible light. The atmosphere scatters both.
4. **Stars from a fixed seed**, not from a chart.
5. **Adaptive exposure from a histogram**, computed and kept on the GPU, with limits and speeds in the scene. A scene can keep a fixed exposure, and older scenes do.
6. **Histories hold exposed light**, so they are scaled when the exposure changes.
7. **Scene version 11** holds the time of day and the exposure's new fields.

## Consequences

- One code path for sun and moon, but never two shadows from the sky at once.
- The light of the sky is rebuilt all day long, which costs time in every frame of a scene with a clock.
- The image depends on the frames before it. Golden cases stay exact because their steps are fixed.
- Constellations are not real.

## Rejected alternatives

- Two directional lights with their own cascades: twice the shadow cost for the minutes of dusk.
- An exposure by the hour: blind to shade, storms and lamps.
- Reading the histogram back to the CPU: a delay of some frames and a wait on both backends.

## Future reconsideration criteria

- A scene needs a real place and date, or a real sky chart.
- Sun and moon must cast shadows together.
