# Editor UI baseline before the RHI renderer (M46 / 0047:T012)

Recorded 2026-12-22 by [0047:T012](../../.specify/specs/0047-cross-platform/tasks.md) so that
0047:T013 can compare the editor's UI on the RHI renderer (`editor/ui`) with the ImGui Vulkan
backend it replaces ([ADR-0047](../decisions/ADR-0047-cross-platform-foundations.md) Decision 3).
These are recorded figures, not budgets.

## Provenance

- Revision: main `f32292c` plus a throwaway patch, never committed, kept locally as
  `build/t012-evidence/old-ui-baseline.patch` with its log `old-ui-baseline.log`. The patch adds:
  - a `rhi::ScopedLabel` around the swapchain rendering that holds `ImGui_ImplVulkan_RenderDrawData`
    (the clear and the UI), read through `Device::gpu_timings()`;
  - a steady-clock delta around `ImGui_ImplVulkan_RenderDrawData` (CPU recording of the UI only;
    `ImGui::Render()` and the panels' own work are outside it);
  - 240-frame averages of the draw data and `Device::memory_budget()`.
- Scenario: `aurore scenario run` of `[{"frame": 0}, {"frame": 1199}]` on a fresh copy of
  `projects/Sandbox` with its default scene. The replay is hidden, uses a fixed 1/60 s step and the
  default dock layout (no `imgui.ini`), and the window is 1584 x 861 (`format=50`, B8G8R8A8_SRGB,
  3 swapchain images).
- Machine and build: Windows 11, AMD Radeon RX 7900 XTX (driver 2.0.416), msvc-debug, Vulkan
  validation on.

## Figures

The first 240-frame window includes startup. The last four agree within 0.001 ms.

| Window | UI CPU ms | UI pass GPU ms | Vertices | Indices | Lists | Commands |
|---|---|---|---|---|---|---|
| frames 1-240 | 0.148 | 0.0579 | 4105 | 6608 | 8 | 21.8 |
| frames 241-1200, each window | 0.108-0.109 | 0.0579-0.0581 | 4110 | 6615 | 8 | 22 |

- Font atlas: one 512 x 128 RGBA texture, 262,144 B.
- Device memory in use (whole process, `memory_budget().usage_bytes`): 440,455,168 B, unchanged
  over the run.
- The backend's buffers were not measured. They are calculated from the code (no
  `MinAllocationSize`), one exact-size pair per swapchain image: 3 x (82,200 B of vertices +
  13,230 B of 16-bit indices), about 286 KB.
- The RHI renderer's buffers, calculated the same way, are one pair per frame slot
  (2 slots) at its growth policy: 2 x (131,072 B of vertices + 65,536 B of 32-bit indices),
  393,216 B, plus the same atlas.

## How to repeat

Apply the patch to the revision, build msvc-debug, then run the scenario on a project copy:

```powershell
$work = Join-Path $env:TEMP (New-Guid).Guid
Copy-Item -Recurse projects/Sandbox $work
'[{"frame": 0}, {"frame": 1199}]' | Set-Content "$work/base.json"
./build/msvc-debug/tools/aurore_cli/aurore.exe scenario run "$work/base.json" --out "$work/run" --project $work
Select-String -Path "$work/run/editor.log" -Pattern '\[T012\]'
```

## After the cutover (0047:T013)

Recorded 2026-12-22 on `f4eefae` plus a throwaway patch, never committed, kept locally as
`build/t013-evidence/rhi-ui-measure.patch` with its logs. The patch measures the same frames, with
the CPU time of `UiRenderer::prepare` (texture requests and translation) plus `UiRenderer::record`
(buffer writes and draw recording) in place of `ImGui_ImplVulkan_RenderDrawData`, and splits it.
Same scenario, machine and build as above.

| Window | UI CPU ms | Translate | Buffer writes | Draw recording | UI pass GPU ms | Vertices | Indices | Draws |
|---|---|---|---|---|---|---|---|---|
| frames 241-1200, each window | 0.203-0.219 | 0.031-0.033 | 0.006-0.007 | 0.164-0.178 | 0.0586-0.0590 | 4110 | 6615 | 22 |

- Draw recording holds 9 `bind_group` calls a frame, about 0.084 ms together; the rest is the
  scissor and draw calls. [TD-0013](../technical-debt.md) holds the follow-up.
- Before `f4eefae` the translation took 0.18 ms: each index went through the checked accessors of
  the Debug build. Filling a pre-sized range brought the total from 0.35 ms down.
- Device memory in use: 437,964,800 B, 2,490,368 B less than the old backend (no ImGui
  descriptor pool or pipeline of its own). UI buffers 393,216 B as calculated above; the atlas is
  the same 512 x 128 texture.

## At the M46 convergence (0047:T018)

Measured 2026-12-23 on `5e3e02c` with the T013 patch, same scenario, machine and build, two runs.
Each window of frames 241-1200: UI CPU 0.186-0.192 ms, UI pass GPU 0.058 ms, 4110 vertices,
6615 indices, 22 draws, 437,964,800 B of device memory. No regression since T013;
[TD-0013](../technical-debt.md) stays open.

## The new interface (M49 / 0051:T012)

Measured 2026-12-25 on `3b89aef` with a throwaway patch, never committed, kept locally as
`build/m49-t012/ui-measure.patch` with its log. Same machine and 1584 x 861 window. The
scenario is `[{"frame": 0, "capture_window": true}, {"frame": 1199}]`, since a replay only gets the
default arrangement when it saves the window. Frames 241-1200, two runs each; the last row is one run.

| Build | UI CPU ms | Translate | Buffer writes | Draw recording | UI pass GPU ms |
|---|---|---|---|---|---|
| msvc-debug, validation on | 0.387-0.399 | 0.030-0.031 | 0.008 | 0.346-0.358 | 0.063-0.066 |
| msvc-release, validation on | 0.233-0.255 | 0.008-0.009 | 0.006 | 0.220-0.241 | 0.063-0.066 |
| msvc-release, validation off | 0.032 | 0.007 | 0.005 | 0.019 | 0.063 |

- A frame has 27 draws, 10 shapes in 10 batches, 4720 vertices, 9210 indices and 16 `bind_group`
  calls (9 before M49: each batch of shapes makes the next draw bind its image again). The buffers
  take 524,288 B. Device memory is 437,964,800 B, as at the M46 convergence.
- In Debug the interface costs twice the CPU time of M46 (0.19 ms), and 0.005 to 0.008 ms more on the GPU.
- Validation is most of the recording time in Release: without the layer, the 16 binds take 0.008 ms
  together. The editor always turns the layer on; the last row changed that in the patch only.
