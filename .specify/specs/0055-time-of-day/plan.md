# Plan: 0055 - Time of day

Status: APPROVED (2026-12-29) — [decision batch](spec.md#decisions), [ADR-0059](../../../docs/decisions/ADR-0059-time-of-day.md)

## Design

- **Settings.** `world::TimeOfDay` is an optional entry of the scene beside the sky: hour, minutes per day, the height of the noon sun, the direction of north and the phase of the moon. A pure function gives the directions of sun and moon for an hour.
- **Clock.** The time passes on the clock of Play, as the weather does. The editor shows the authored hour, and a slider previews others without an edit until it is released.
- **Sun.** With a clock, the first directional light takes its direction from it, and its rotation in the Inspector is read-only with the reason. Its colour and intensity stay authored.
- **One key light.** Sun and moon share `LightData[0]` and its cascades. The change happens at dusk when neither gives visible light. The twilight stays, since the sky takes both sources.
- **Moon.** The atmosphere scatters its light as it does the sun's. A disc with a phase is drawn behind the clouds.
- **Stars.** Made from a fixed seed, with brightness and colour, turning with the clock. No chart is downloaded. They fade with the brightness of the sky.
- **Light of the sky.** It is rebuilt when the sun has moved by a set angle, spread over frames and faded in every sky, not only under clouds.
- **Shadows.** The cascades turn with the light in small steps if their edges crawl.
- **Exposure.** A compute pass builds a histogram of the image's brightness and moves the exposure towards its target. The value stays on the GPU and serves the next frame. The histories of the fog and the clouds are scaled by the ratio of the two exposures. A cut, such as loading or Stop, adapts at once.
- **KI-0034.** The fog's history starts anew when the light of the sky appears.
- **Content.** `day_scene.json`: the terrain and some plants of the vegetation scene, with a clock of two minutes per day.

Working values that T005 sets: angles, speeds, limits, the brightness of moon and stars.

## Files

| Part | Where |
| --- | --- |
| Settings, sun path, scene version 11 | `engine/world` (`time_of_day.hpp`, new; `sky_settings.hpp`), `engine/scene_io` |
| Clock, panel, commands | `editor/scene_clock.*`, `editor/sky_panel.*`, `editor/sky_authoring.*`, `editor/light_feed.*`, `editor/play_session.*` |
| Moon, stars, two sources | `shaders/atmosphere_*.slang`, `shaders/environment_background.frag.slang`, `engine/lighting`, `atmosphere_feature.*` |
| Light of the sky, fog | `sky_environment_feature.*`, `fog_feature.*`, `cloud_feature.*` |
| Exposure | `engine/scene_renderer/src/features/exposure_feature.*` (new), `shaders/layouts/environment.slang` |

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro, one case at a time. The present cases change no pixel beyond KI-0029, unless the task says so.
- **U.** One short editor session on a copy of the Sandbox ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **G.** All cases and U on Windows.
- **P.** State checks.

## Human demo

A Release editor on the day scene. In Sky, drag Hour: the sun crosses the sky, the light turns orange, the moon rises and stars come out. Press Play: a day passes in two minutes without a jump. Walk into the shade of the trees at noon: the image brightens in a second or two. Stop: the authored hour is back.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/day_scene.json
```
