# Plan: 0052 - Volumetric clouds

Status: DRAFT (2026-12-26) — [decision batch](spec.md#decisions), [ADR-0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md)

## Design

- **Noise.** Shape 128³ (Perlin-Worley and three Worley octaves), detail 32³, coverage 512². Computed on the GPU the first time a scene has clouds.
- **Density.** Coverage and type choose a profile over the height of the layer, the shape noise fills it and the detail noise wears its edges. A C++ twin in `lighting` is the reference of the tests.
- **March.** Long steps in empty air, short ones in clouds, a start offset that changes each frame, exact integration over a step, an early end when nothing more shows. The output is light, transmittance and mean depth.
- **Rebuild.** History at half resolution, moved with the camera and the wind by the mean depth, limited to the neighbours' range. It is dropped on a load, a cut, a resize, Play and Stop, and a change of settings, as for the fog.
- **Drawing.** The post pass enlarges the clouds with the scene's depth, so that ridges stay sharp, applies the haze at their depth and draws them before the fog.
- **Shadows.** A 512² map of transmittance around the camera, snapped to its texels. `lit_common.slang` and `fog_inject.comp.slang` read it. Without clouds a flag skips the read.
- **Sky light.** `atmosphere_sky_cube.comp.slang` marches the clouds with few steps. The present 5 slices run again at a rate that the quality level sets.
- **Editor.** A "Clouds" section after "Sky and exposure", drawn from the field table. Clouds need the computed sky; without it the section says so.
- **Quality.** Steps, light samples, shadow size and rate of the sky light, from Low to Ultra.

## Order

1. T001 and T002 prepare the RHI and the data. T003 draws the first clouds: from here the result is visible.
2. T004 makes them fast. T005 and T006 tie them to the ground, the fog and the light.
3. T007 sets the look and the time on the Mac with the human. T008 checks Windows. T009 converges.

## Risks

The four of [research.md](research.md#risks).

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro. The nine present cases change no pixel beyond KI-0029.
- **U.** One short editor session on a copy of the Sandbox ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **G.** All cases and U on Windows.
- **P.** State checks.

## Human demo

A Release editor on the cloud scene. Clouds drift with the wind, their shadows cross the hills, and turning the sun lights them from white to red.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/cloud_scene.json
```
