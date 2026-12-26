# Plan: 0052 - Volumetric clouds and weather

Status: APPROVED (2026-12-26) — [decision batch](spec.md#decisions), [ADR-0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md)

## Design

- **Maps and noise.** A cloud map of 512² with the density of both layers, tiling over 32 km, made again when coverage changes. Its seed is fixed: weather states with different seeds could not blend without a jump. Shape noise 128³ (Perlin-Worley and Worley), detail noise 32³. All computed on the GPU for the first scene with clouds.
- **Density.** The map gives the place, a profile over the height gives the kind (flat, heaped, towering), the noise carves the edges. One shader file serves every pass, and a C++ twin in `lighting` is the reference of the tests.
- **Near.** `fog_inject.comp.slang` adds the clouds' density to the fog's in the volume. A scene with clouds and no fog uses the volume with an empty fog while clouds are in its reach.
- **Far.** The march starts where the volume ends, or at the layer, with an offset that changes each frame. Its step is halved at the edge of a cloud, each step is integrated exactly, and it stops at the scene's depth or when nothing more shows. It returns light, transmittance and the depth weighted by transmittance.
- **History.** Moved by that depth and the wind, limited to the 3x3 neighbours without those at another depth. It is dropped on a load, a cut, a resize, Play and Stop, and an edit; never by a weather transition.
- **Drawing.** The post pass enlarges the clouds by depth, so that ridges stay sharp, applies the haze once and draws them behind the near volume.
- **Shadows.** A map from the sun around the camera, snapped to its texels, blurred. `lit_common.slang` and the fog read it. Without clouds a flag skips the read.
- **Sky light.** The sky's source cube marches the clouds with few steps and no detail. The present 5 slices run again at a rate that the quality level sets.
- **Weather.** `world` holds the states and a pure function from the sequence and the time to one set of clouds, fog and wind. The renderer sees only that result. The drift of clouds and fog adds up frame by frame, so a change of wind causes no jump.
  A scene without `weather` uses its own clouds, fog and wind, as today.
- **Editor.** Sections "Clouds" and "Weather" drawn from field tables, and commands to choose a state. Clouds need the computed sky; without it the section says so.
- **Quality.** Rays per frame, steps, light samples, shadow size and rate of the sky light, from Low to Ultra.

## Order

1. T001 and T002 prepare the RHI and the data. T003 draws the first clouds: from here the result is visible.
2. T004 makes them clean and stable, T005 fills the inside. T006 to T008 tie them to the ground, the fog and the light.
3. T009 brings the weather. T010 sets the look with the human on the Mac. T011 checks Windows. T012 converges.

## Risks

Those of [research.md](research.md#risks), and one more: the hand-over between volume and march can show as a ring around the camera. Both use the same density and light, and T005 checks it from inside a cloud.

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro. The nine present cases change no pixel beyond KI-0029.
- **U.** One short editor session on a copy of the Sandbox ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **G.** All cases and U on Windows.
- **P.** State checks.

## Human demo

A Release editor on the cloud scene. Clouds drift with the wind and their shadows cross the hills. Turning the sun lights them from white to red. The camera can fly into one. In Play the weather goes from clear to overcast and back.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/cloud_scene.json
```

## Convergence (T012)

The code of M36 was read against R1 to R10, this plan and ADR-0055. No code changed in T012.

| Requirement | Evidence |
| --- | --- |
| R1, R2 | T003, T008, T010: both layers and the thin clouds at noon, sunset and low sun; the look accepted by the human |
| R3 | T003 to T005: behind terrain and through a cloud, on the Mac; T011: a flight through a cloud on Windows, without a spike |
| R4 | T004: at rest, turns, moves and cuts, at High and Low |
| R5 | T006: shadows under their clouds at three sun heights, moving with them; shafts in the fog |
| R6 | T007: a covered sky darkens and greys ambient light and reflections, without a jump |
| R7, R8 | T002, T003, T009: undo, save and load, Play and Stop, five states, a continuous sequence that repeats |
| R9 | T004 to T007, T010, T011: each level timed, both hosts recorded, no goal for now (human, 2026-12-26) |
| R10 | T010, T011, T012: the nine earlier cases keep their image on both hosts (on the Mac within KI-0029), validation clean |

Differences and limits:

- **More than planned:** under a closed cover the air and the far ground take the clouds' light in place of the clear sky's (T010). The sky's light fades from one build to the next (T007). The editor's list of GPU times shows means, so that it stays readable (T007).
- **Time:** a forest under clouds takes up to 10.5 ms at 1920x1080 on the M2 Pro, so it misses 120 frames per second. 2462x1184 was not measured with clouds.
- **Low and Medium** march one pixel in four: edges just revealed are rough for some frames.
- **Shadows** follow single clouds within 6 km of the camera. Farther away the ground gets the mean of the cover.
- **The pattern** repeats every 32 km, and its seed is fixed: all scenes with the same settings have the same clouds.
- **Not recorded:** an edit of the Inspector's fields with the pointer in the live window. Tests and commands made the edits.
