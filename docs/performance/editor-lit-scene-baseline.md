# Editor lit-scene measurement baseline (M19 / 0021:T006)

Recorded 2026-11-02 by [0021:T006](../../.specify/specs/0021-editor-lit-scene-rendering/tasks.md#atomic-tasks) for the DoD benchmark duty. ADR-0020 approves no budget: these are recorded figures, not pass/fail limits and not a portable performance promise. See [TD-0007](../technical-debt.md) for what they do not cover.

## Provenance

- Revision: main `33b3b63` (PR#119 merged) plus a THROWAWAY, never committed patch of `VulkanDevice::render_frame` (kept outside the repository, retained locally as `build/t006-evidence/m19t006/m19t006-perf.patch`): a bottom-of-pipe `vkCmdWriteTimestamp` after the swapchain transition and one before the present transition of each recorded frame (2 slots, read back after the slot's in-flight fence), a steady-clock delta between `render_frame` calls and the CPU time inside the recording callback, 240-frame averages, `vmaCalculateStatistics` allocator totals.
- Machine: Windows 11 10.0.26200 x64, AMD Radeon RX 7900 XTX driver 2.0.395, Vulkan API 1.4.349, display 2560x1440 at 96 DPI (100%), refresh-paced presentation (wall time 6.066-6.067 ms in every state).
- Build: msvc-debug (the msvc-release tree did not configure in that environment), Vulkan validation layers on, editor window 1584x861, rendered image 1218x807, the selected tab only, the idle-power GPU clock (not locked or driven).
- Method of the figures: the last five steady 240-frame windows of each state; the first window after a change is transitional and omitted. The default-scene rows are from a second run of the same patch (the first run's console output was not retained; agreement within 0.01 ms GPU).

## Figures

GPU time is the timestamped span of the whole recorded frame (shadow cascades, light culling, the tab pass and ImGui). The CPU column is only the time inside the callback passed to `render_frame` (a Debug-build figure): draw collection, light feed, `SceneRenderer::begin_frame` and the ImGui frame build are NOT inside it, so it is not a frame time.

| Scene (Renderer tab unless stated) | Sun shadows | GPU ms | CPU record ms |
|---|---|---|---|
| Default scene (4 meshes + Sun), Viewport tab (unlit) | n/a | 0.062 | 0.19 |
| Default scene | on | 0.105-0.107 | 0.31-0.32 |
| Default scene | off | 0.071 | 0.21 |
| `rock.glb` hierarchy (145 + 5 entities, 123 sub-mesh draws) | on | 0.64 | 1.57 |
| `rock.glb` hierarchy | off | 0.183 | 0.64 |
| `rock.glb` hierarchy, Viewport tab (unlit) | n/a | 0.177 | 0.63 |
| 64 lights (Sun + 63 point lights, 4 default meshes) | on | 0.192 | 0.53 |
| 64 lights | off | 0.156 | 0.42 |
| 64 lights, Viewport tab (unlit, 63 markers) | n/a | 0.065 | 0.41 |

Memory (allocator totals of the whole Debug process): 139,470,284 B (133.0 MiB) in the first seconds after launch, 134,096,332 B (127.9 MiB) after the first tab switch or scene load (the 5.1 MiB drop is consistent with the tab images being recreated at the docked extent: logged `RG32 image allocation` 1568x826 then 1218x807 — an inference, not queried), about 161 MiB with the `rock.glb` hierarchy (about 28 MiB for its 528,291 vertices and 3,121,227 indices). Calculated from code and logs, not separately measured: shadow map 4 x 2048 x 2048 x 4 B = 67,108,864 B (device-global); instance buffers 2 x 1024 x 96 B = 196,608 B; one tab's images at 1218x807 about 16.4 MB (colour 3,931,704 B, depth 3,931,704 B, entity-id 8,585,216 B logged); light and cascade buffers 3,072 B and 320 B.
