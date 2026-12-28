# ADR-0052: The Mac editor and image parity between backends

Status: ACCEPTED (2026-12-24)

- **Research:** [0049 research](../../.specify/specs/0049-mac-editor/research.md).
- **Decision batch:** [0049 spec](../../.specify/specs/0049-mac-editor/spec.md#decisions), D1 to D5,
  answered by the human on 2026-12-24 and recorded there verbatim. D1 joined M49 to M48, so the bundle was redrafted and D5 asked after it.
- **Amends:** [ADR-0040](ADR-0040-agent-tooling.md) Decision 3 (references and metric), [ADR-0051](ADR-0051-metal-backend.md) Decision 1 (content of M48 and M49),
  [ADR-0038](ADR-0038-agentic-foundation-program.md) (M49 joins M48).
- **Extends:** [ADR-0002](ADR-0002-build-and-dependencies.md) (one dependency), [ADR-0047](ADR-0047-cross-platform-foundations.md) Decisions 2 and 3.

## Context

M47 delivered the Metal backend. ADR-0051 put the lit scene and the Mac editor in M48, the other scenes in M49, and left the image metric to M48.
A prototype drew all nine golden scenes on the M2 Pro with clean validation and no change in the renderer or the backend.

## Problem

What should M48 contain, and how is a Mac image judged, when up to 54% of its pixels differ invisibly from the Windows reference?

## Options

- **Content:** the editor and nine scenes; the lit scene only; M48 and M49 together.
- **References:** an exact Mac set and a limit against Windows; the limit only; the exact set only.
- **Metric:** NVIDIA FLIP; our own FLIP; the plain error.
- **Viewport on Retina:** every pixel with an option for half; every pixel; one pixel per unit.
- **Default on the Mac:** High with a goal of 120 frames per second; High with 60; the computed Medium without a goal.

## Decision

1. **Content.** M48 takes over M49. It delivers the Mac editor, its automation, the samples, the nine golden scenes, the performance work and the table of
   features by backend. The number M49 goes to the editor UI (human, 2026-12-24, [ADR-0038](ADR-0038-agentic-foundation-program.md)).
2. **Two comparisons on the Mac.** Zero changed pixels against a Mac set in `tests/golden/metal/`, and a perceptual limit against the Windows set. Windows stays exact against its own set.
   *Amended 2026-12-24 (0049:T004, approved by the human):* `grass` and `foliage` do not repeat every pixel on the Mac, so against the Mac set they may
   change 200 pixels by 16 levels ([KI-0029](../known-issues.md)). The other seven stay at zero.
   Amended on 2026-12-26, accepted by the human: `foliage` and `grass_low` may change 500 pixels by 32 levels; the other six stay at zero.
   Amended on 2026-12-28 (0054:T009, accepted by the human): for `character_run` the perceptual limit does not decide, because the physics of the
   two hosts places the character about a millimetre apart ([KI-0032](../known-issues.md)).
3. **FLIP, by its worst tile.** NVIDIA's header, pinned by commit in an overlay port and private to the CLI. The limit applies to the highest mean over 40x40 tiles,
   because a mean over the image misses a small fault.
4. **Full density.** The viewport renders every pixel of the display, with a View option for half resolution. A fixed render size ignores the display.
5. **Speed.** High is the default on the M2 Pro, through the rule of ADR-0044 Decision 4 with another limit for shared memory. The goal is 120 frames per second at
   full density in the nine scenes. A scene that misses it is named with its cost.
   *2026-12-24 (0049:T007):* three scenes miss it by far, `grass`, `grass_low` and `foliage` ([frame times](../performance/mac-frame-times.md)).
6. **Second queue.** ADR-0044 Decision 1 applies: it is built, measured on the real frame and merged only if the GPU frame gets faster.
   *Deferred by the human on 2026-12-24*, with the table of features by backend.

## Consequences

- A change of the renderer that alters images updates two sets, one on each host: about 21 MB more in Git LFS each time.
- A macOS update may change the exact Mac images. The perceptual limit then says whether it matters.
- The default viewport of a Retina Mac shades four times the pixels of today's. The 120 frames per second of the foliage view in the prototype were those of the plain Viewport tab; the Renderer tab reaches 22 (0049:T007).
- A pull request also builds the editor on the hosted Macs.

## Rejected alternatives

- The lit scene only: it would hold back scenes that already draw.
- M49 apart: the draft's recommendation. The human preferred one milestone, with the demo of the editor possible before its performance work.
- Only the perceptual limit: small Mac regressions would pass.
- Only the exact Mac set: the hosts could drift apart at each update.
- The plain error by tile: a margin of 1.3 between a healthy scene and a fault, against 2.2.

## Future reconsideration criteria

- NVIDIA's code gives values that contradict the research, or a harmless change fails the limit repeatedly.
- A second Apple GPU gives other bytes, so one exact Mac set no longer fits.
- T007 shows that full density cannot hold an interactive rate.
