# ADR-0054: The editor's own interface framework, in stages

Status: ACCEPTED (2026-12-24)

- **Research:** [0051 research](../../.specify/specs/0051-editor-ui/research.md).
- **Decision batch:** [0051 spec](../../.specify/specs/0051-editor-ui/spec.md#decisions), D1 to D8, answered by the human on 2026-12-24 and recorded there verbatim.
- **Amends:** [ADR-0010](ADR-0010-editor-architecture.md) (toolkit, inspector registry, one selected entity), [ADR-0018](ADR-0018-editor-authoring-essentials.md) sections 1 and 3 (keys, Escape), [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) section 6 (two view tabs),
  [ADR-0026](ADR-0026-editor-play-stop.md) section 5 (Escape in edit mode), [ADR-0045](ADR-0045-jobs-physics-scale-asset-residency.md) Decision 6 (CORE-13), [ADR-0047](ADR-0047-cross-platform-foundations.md) Decision 3 (what the UI renderer draws).

## Context

The editor grew one panel at a time. It has a bitmap font, two view tabs, keys written in two places, one selected entity, nine hand-written inspector sections, and it closes without a question when work is unsaved (KI-0030).
M40 and M41 put every action behind a command registry, and M46 gave the editor its own UI renderer on both hosts. ADR-0038 places the rewrite of the interface on top of them.

## Problem

How does the editor get a fully tailored interface, usual to people who know other engines and cheap to extend, while it stays usable at every step and scene files do not change?

## Options

- **Toolkit:** our own framework in stages; our own framework at once; ImGui for good with a custom look; RmlUi; Qt.
- **Fields:** a description per simple component that the Inspector reads; the same also driving the scene files; hand-written sections.
- **Selection:** a group with common fields; a group that only moves, copies and deletes; one entity.

## Decision

1. **Our own framework, in stages.** The aim is an interface framework of our own, drawn by the RHI.
   - **M49:** a library of our own widgets, style and shapes. Panels use only this library; a check enforces it. ImGui works below it for input, focus, text fields, docking and tables. Inter and Lucide are bundled with their licences.
   - **Later milestone:** our own core replaces ImGui below the widgets, and the panels do not change. Its scope and date come from its own objective.
   - The human picks the style in the real editor.
2. **One view and a new default layout.** The view is lit by default with an unlit switch. The Inspector has its own column and shows the settings of the scene when nothing is selected. An older saved layout is replaced once and kept as a backup.
3. **Unsaved work is asked about.** The history knows the saved position. Close, Quit, New and Load ask: Save, Don't Save, Cancel. Escape never quits. Automation gets a refusal, never a dialog.
4. **One table of keys** runs registry commands and gives the menus their texts. W, E and R move, rotate and scale.
5. **Several entities** form an ordered selection with one main entity. A group action is one undo step.
6. **Described fields.** `world` describes the fields of simple components; the Inspector draws them. The serializers and the scene format do not change, and a test keeps both in agreement. The scheduler and data-driven actions of CORE-13 stay deferred.
7. **Checks.** A command saves the whole window as an image. Logic stays free of ImGui and is tested on the CPU.

## Consequences

- A new simple component needs a description instead of a hand-written section.
- T no longer selects the move tool, and Escape no longer closes the editor.
- The repository holds two font files with their licences.
- Until ImGui is replaced, its limits stay: no text shaping, no accessibility, one system window.
- Part of the widget code that talks to ImGui is written again in the later milestone. The style, the shapes and the panels stay.
- The lit view opens first, which is slow in the vegetation scenes on the M2 Pro until M50.
- Nothing clicks the interface automatically. The captures are looked at, and the logic is tested without it.

## Rejected alternatives

- Our own framework at once: layout, text, focus, docking, menus and trees come before any visible gain.
- ImGui for good: layout, animation, complex scripts and accessibility stay limited.
- RmlUi: a good look through CSS, but docking, trees and tables would still be ours to write, and every panel changes at once.
- Qt: a second renderer, a large dependency and LGPL duties, for a look that is not ours.
- Fields that also drive the scene files: strict messages and migrations would move at the same time as the interface. It can follow with the same description.
- C++26 reflection: absent from Microsoft's conformance page on 2026-12-16.
- Dear ImGui Test Engine: a dependency under its own licence, for clicks that few checks need today.

## Future reconsideration criteria

- C++26 reflection reaches MSVC and Apple Clang.
- The editor needs several system windows, text that ImGui does not handle, or an interface for games: the later milestone then comes earlier.
- Defects of clicks and focus come back although the logic is tested.
