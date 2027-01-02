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

On Windows, which opens the Debug editor:

```powershell
./scripts/dev.ps1 build
```

```powershell
./scripts/dev.ps1 editor -Scene Assets/Scenes/day_scene.json
```

## Convergence (T007)

The code of M52 was read against R1 to R10, this plan and ADR-0059. No behaviour is missing and no code changed. One part differs from the design above: the cascades do not turn in small steps, which would move every edge at once, but about their own centre ([research](research.md#methods)). ADR-0033 still announced the night and the exposure, ADR-0034 did not name the exposure that changes, and the architecture map, the readme and the roadmap did not know M52. All are corrected.

| Requirement | Evidence |
| --- | --- |
| R1 | T001, T006: the hour is set with one undo step per drag and passes in Play; Stop brings back the authored hour |
| R2 | T001 to T003, T005: sky, clouds, fog and shadows follow the sun through a whole day |
| R3 | T002, T005: the moon lights ground, clouds and fog and casts shadows; stars show in a clear sky and are gone behind clouds and by day |
| R4 | T002, T003, T005, T006: steps of a minute from 17:00 to 7:00 and consecutive frames at dusk, dawn and the handover show no jump |
| R5 | T004: the image settles at the set speeds and never passes its target; fog and clouds keep their look on the way |
| R6 | T003, T006: a dark scene with fog opens dark from its first frame on both hosts (KI-0034, closed) |
| R7 | T001, T004, T006: version 11 keeps every value; older scenes load with a fixed sun and a fixed exposure; a broken value is refused with its cause |
| R8 | T005, T006: `day_scene.json` and its golden cases at dawn and at night on both hosts, accepted by the human |
| R9 | T003 to T006: [Mac](../../../docs/performance/mac-frame-times.md#a-day-outdoors) and [Windows](research.md#on-windows-0055t006) times, shown to the human |
| R10 | T001 to T007: the ten cases without fog at the start keep their image on both hosts (on the Mac within KI-0029), and the twelve of R6 have new ones; validation clean |

Limits:

- **Dawn turns pink** in about a second of a day of two minutes. The human saw it and wants it so.
- **Clouds before a low sun** darken and light the ground within a few frames in such a short day. Each shadow passes once. No automated test covers this.
- **After a jump of the hour** one frame still has the old light of the sky.
- **With the sun some 9 degrees down** the half floats of the scattering lookup lose up to 14% of a channel, on both hosts.
- **The sky is a model:** day and night are equally long, and the stars are not a real chart (ADR-0059).
- **Not tried by hand on Windows:** the fields of the panel with the mouse. The editor's CLI and tests changed them.

For M53, glow and fire, and M25, the reference scene:

- **Golden cases:** the suite has 24, the most that `golden.cpp` takes. The first new case has to raise that limit.
- **The exposure leaves out** the darkest and the brightest tenth of the image, so small lamps do not move it. It measures what `compose.slang` returns, so a halo added after that in the post pass does not count.
- **New light is written in the frame's exposure,** which changes: multiply it by `exposure_multiplier(frame.exposure[0])`, and scale any new history of light by `ExposureState::change`.
- **Time:** the day scene takes 13.7 to 15.1 ms of the 16.7 ms goal on the M2 Pro, 6.3 ms of them for the scene pass with its trees. The light of the sky costs 0.6 ms in a day of two minutes and 0.15 ms in one of an hour.
