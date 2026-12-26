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
