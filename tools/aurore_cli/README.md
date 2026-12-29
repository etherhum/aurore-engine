# Replay a scenario

From the repository root in PowerShell, with a Debug build and a Vulkan GPU, run the [example](replay.json) on a fresh project copy.

```powershell
$work = Join-Path $env:TEMP (New-Guid).Guid
Copy-Item -Recurse projects/Sandbox $work
./build/msvc-debug/tools/aurore_cli/aurore.exe scenario run tools/aurore_cli/replay.json --out "$work/run" --project $work --scene "$work/Assets/Scenes/character_course.json"
Get-ChildItem "$work/run"
```

The hidden editor plays the course, moves, jumps, turns and stops. Expect exit code 0, `editor.log` and two lit 1920×1080 captures, `frame-00002.png` and `frame-00012.png`. Use a new directory each time. PNG creation refuses existing files. The CLI prints the output directory and child exit code as JSON. Omitting `--out` uses the scenario filename with `.out` appended.

The equivalent editor invocation is `aurore_editor --scenario <file> --out <dir>`. Both forms accept `--project`, `--scene`, `--fixed-step <seconds>` and `--render-size WIDTHxHEIGHT`. The usual editor project and demo scene defaults apply. Relative paths resolve from the working directory. The step defaults to 1/60 s. Replay ignores ImGui layout files and live Play devices and runs without the automation pipe. It still needs a Vulkan device and a Windows desktop capable of creating a swapchain.

On a Mac the tool is `build/macos-debug/tools/aurore_cli/aurore`, with the same arguments. It needs a GPU with Metal 4 and a user session.

## Scenario file

Use a nonempty UTF-8 JSON array up to 1 MiB. Only run trusted scenarios. Commands have the same file access and side effects as in the editor.

- Each object requires an integer `frame` from 0 to 35999 in strictly increasing order. Every frame runs from zero through the last entry, including gaps.
- Optional `commands` lists objects with a registry `name` and optional `args` object. They run in order before simulation. Operations that open dialogs need a `path`. Unsaved work is dropped without a question. Omit `file.quit` and use the capture fields instead of `capture_view` and `editor.capture`. A failed command ends replay with nonzero status and a frame diagnostic in the log.
- Optional `input` applies for one frame during Play. `move` is [right, forward] with length at most one. `look` is [right, up] in mouse counts. `jump` is a held boolean with edges derived from consecutive frames. `run` is a held boolean. Missing values are neutral.
- Optional `heatmap: true` selects the cluster light-count debug view for that frame only.
- Optional `cover: true` shows the map from above in place of the scene for that frame only: the heights around the camera, x to the right and z down. The scale runs from black 16 m below the camera to white 16 m above it. Blue has no surface.
- Optional `capture: true` writes the current frame after GPU submission. Omission skips capture.
- Optional `capture_window: true` also writes the whole editor window with its panels, as `window-NNNNN.png`. The panels then take the default layout, whose view starts at frame 1.

## Golden images

Run from the repository root in PowerShell with a Debug build, Git LFS and the same GPU requirements as replay.

```powershell
git lfs pull
./build/msvc-debug/tools/aurore_cli/aurore.exe golden compare
```

For a focused check, run `./build/msvc-debug/tools/aurore_cli/aurore.exe golden compare --scene grass`. Specify one exact case key from the manifest, not a filename. For example, `grass` and `foliage` use the same scene with different cameras. An unknown case or malformed option exits with code 2 before rendering. Updates reject filters.

The [suite](../../tests/golden/suite.json) contains twenty-two camera, lighting, weather, quality and character setups; all but `grass_low` use the High quality. Each runs in a fresh editor on a disposable project copy, applies commands at frame 0, and captures frame 8, or its own `frame`, at 1920×1080 with a 1/60 s step. A case with `play` starts Play at frame 1, holds the `input` of each of its steps for `frames` frames, with the fields of a scenario, and captures the frame after them. The JSON report names the output folder under `build`. Each scene keeps its scenario, log and actual PNG. The temporary project is removed after all cases run.

- Exit 0 means every selected scene passed. Exit 1 means at least one visual difference exceeded its limits. Exit 2 indicates a setup, replay or file error.
- Compare decoded sRGB bytes. The final viewport is opaque, so alpha and PNG encoding differences do not count. A pixel with any changed RGB channel counts once. The report includes the peak absolute channel error and the mean absolute error over all channels in [0,255].
- `flip_mean` and `flip_worst_tile` tell how visible the difference is, from 0 to 1, with [NVIDIA FLIP](https://github.com/NVlabs/flip): the mean of the image, and the highest mean over a tile of 40x40 pixels with its top-left corner. On Windows they do not decide. They are for two GPUs whose images never match exactly ([ADR-0052](../../docs/decisions/ADR-0052-mac-editor-and-image-parity.md)), and an identical image scores 0. A Debug build with MSVC takes several seconds per differing image.
- Both `max_changed` (pixels) and `max_error` (channel levels) must hold. All limits start at zero based on repeated RX 7900 XTX runs. Different drivers or GPUs may produce different results. Inspect each failing scene's `difference.png` (absolute RGB errors multiplied by 16 and clamped) before changing any limit.
- To test a failure, in a disposable checkout append `{"name":"entity.set","args":{"guid":"5354415200000021","component":"Light","value":{"intensity":25000}}}` to the noon commands and compare. Expect a noon failure and a difference map.
- **On a Mac** both sets count. `changed`, `max_error`, `mean_error` and `map` compare with the Mac set in `tests/golden/metal/`. `flip_worst_tile` compares with the Windows set and must not exceed `max_flip_tile`; above it, `windows_map` shows where. A case may have its own Mac limits under `metal` in the suite ([KI-0029](../../docs/known-issues.md)). `hosts_differ` names the known issue of a case whose hosts differ visibly: its FLIP value is then reported and does not decide ([KI-0032](../../docs/known-issues.md)). With shader validation, `exact` says that only the FLIP limit applies.
- An editor that crashes gives exit code 2 with the signal, never a pass.
- Only `aurore golden update` replaces reference PNGs. It writes the set of the host it runs on. It renders and checks all outputs first. Run it only for intentional visual changes and review the resulting LFS changes before committing.
