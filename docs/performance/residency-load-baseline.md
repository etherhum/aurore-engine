# M45 editor load and Play measurements

Measured 2026-12-21 at 7724b9e on Windows x64, Ryzen 9 7950X3D,
RX 7900 XTX (driver 2.0.416), MSVC Debug, Vulkan validation enabled.
The [job benchmark](job-system-baseline.json) and
[physics benchmark](physics-forest-baseline.json) measure different intervals.

## Reproduce the load

Build with `./scripts/dev.ps1 configure` and `./scripts/dev.ps1 build`.
From the repository root in PowerShell, create a fresh temporary copy, then
launch the editor three times in succession, closing it after each load.

```powershell
$work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid()))
Copy-Item -Recurse -LiteralPath projects/Sandbox -Destination "$work/Sandbox"
python .specify/specs/0046-jobs-and-scale/forest_scene.py "$work/Sandbox/Assets/Scenes"
$exe = (Resolve-Path build/msvc-debug/editor/aurore_editor.exe).Path
Push-Location $work
try {
    foreach ($n in 1..3) {
        & $exe --project "$work/Sandbox" --scene "$work/Sandbox/Assets/Scenes/forest_50k.json" --log-file "$work/demo$n.log" | Out-Host
    }
} finally {
    Pop-Location
}
```

Use the normal editor path. Recorded scenarios synchronously finish loads.
The first launch opened the unlit Viewport. After loading, the operator
selected Renderer and kept the editor layout for subsequent launches.
The file cache was not flushed. Each row is a new process. Timings are
differences between timestamps in the editor log, in milliseconds.

| Launch | Starting Aurore editor → Scene reloaded | Scene reloaded → Assets loaded | Total |
|---|---:|---:|---:|
| 1 | 25,124 | 559 | 25,683 |
| 2 | 25,402 | 2,523 | 27,925 |
| 3 | 25,331 | 2,522 | 27,853 |
| Median | 25,331 | 2,522 | 27,853 |

The first interval includes device and renderer startup, project scan, scene
loading and waits for mesh and material decode. The second runs until the
residency manager reports no pending loads. It includes frames rendered while
uploads progress. Neither interval isolates GPU copy time. These three samples
do not establish a performance trend or a cold-cache bound.

All three loads resolved six mesh and eight material references with zero
missing. Each reported 327 of 3,072 MiB resident, 38 of 8,192 texture slots,
eight materials, zero evictions and a peak of 8.0 of 8.0 MiB uploaded per
frame. These are rounded residency counters. The byte cap applies to
`ResidencyManager::update()`. Explicit `finish()`, other renderer allocations
and CPU waits are outside this metric. See [T005 and T006](../../.specify/specs/0046-jobs-and-scale/tasks.md)
for eviction under pressure and the separate 300-material restart check.

## Play and previews

The first launch ran ten Play/Stop cycles. The editor reported 50,000 trunks
in 64 compounds, 65 bodies overall. Play copy took 331.861–336.474 ms
(median 333.292 ms). Stop took 8.005–8.497 ms (median 8.139 ms).
There was one 31-worker pool startup. The same 58 process thread IDs were
present before Play and at the Play samples. Sampling cannot exclude a
short-lived thread between observations. CorrugatedSteel009 and Rock051
both rendered in the Assets preview pane.

A separate fixed-step scenario at 960 × 540 started Play on frame 0, moved
forward on frames 31–400 and stopped on frame 401. The starting camera target
was (0, 1, 0), distance 6, yaw 0 and pitch 0.2. The character advanced and
then stayed in place against the widened test trunk through captures 200 and
400. The [collision test](../../tests/test_vegetation_collision.cpp) also checks
the character against the solver. Fixed-step frame times are simulated.

Local run artifacts are under `build/m45-live/` in `demo.log`, `demo2.log`,
`demo3.log` and `walk/`. See the [interactive demo](../../.specify/specs/0046-jobs-and-scale/plan.md#human-demo).
