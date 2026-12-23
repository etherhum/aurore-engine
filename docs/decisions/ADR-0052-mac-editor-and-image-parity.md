# ADR-0052: The Mac editor and image parity between backends

Status: PROPOSED (2026-12-24)

- **Research:** [0049 research](../../.specify/specs/0049-mac-editor/research.md).
- **Decision batch:** [0049 spec](../../.specify/specs/0049-mac-editor/spec.md#decisions), D1 to D4.
- **Amends:** [ADR-0040](ADR-0040-agent-tooling.md) Decision 3 (references and metric), [ADR-0051](ADR-0051-metal-backend.md) Decision 1 (content of M48 and M49).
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

## Decision

1. **Content.** M48 delivers the Mac editor, its automation, the samples and the nine golden scenes. M49 keeps performance on the Mac: the second queue and the quality profile.
2. **Two comparisons on the Mac.** Zero changed pixels against a Mac set in `tests/golden/metal/`, and a perceptual limit against the Windows set. Windows stays exact against its own set.
3. **FLIP, by its worst tile.** NVIDIA's header, pinned by commit in an overlay port and private to the CLI. The limit applies to the highest mean over 40x40 tiles,
   because a mean over the image misses a small fault.
4. **Full density.** The viewport renders every pixel of the display, with a View option for half resolution. A fixed render size ignores the display.

## Consequences

- A change of the renderer that alters images updates two sets, one on each host: about 21 MB more in Git LFS each time.
- A macOS update may change the exact Mac images. The perceptual limit then says whether it matters.
- The default viewport of a Retina Mac shades four times the pixels of today's. T007 measures it.
- A pull request also builds the editor on the hosted Macs.

## Rejected alternatives

- The lit scene only: it would hold back scenes that already draw.
- Only the perceptual limit: small Mac regressions would pass.
- Only the exact Mac set: the hosts could drift apart at each update.
- The plain error by tile: a margin of 1.3 between a healthy scene and a fault, against 2.2.

## Future reconsideration criteria

- NVIDIA's code gives values that contradict the research, or a harmless change fails the limit repeatedly.
- A second Apple GPU gives other bytes, so one exact Mac set no longer fits.
- T007 shows that full density cannot hold an interactive rate.
