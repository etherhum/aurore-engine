# Plan: 0042 - Editor automation (M41 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Authority and starting boundary

- [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) owns the design; the research is [0041's research.md](../0041-agent-harness/research.md).
- Starts after M40 (0041:T008) with the registry and session flags. Determinism and capture follow T005 under ADR-0041.

## Order and slices

1. T001 GUID first: the endpoint, scenarios and references all address entities by it. Schema v6 follows ADR-0009's migration rules (`scene_migration.hpp`).
   - The registry generates a nonzero random 64-bit value and retries live collisions. Its GUID pool is read-only to callers. The reverse index maps each GUID to a full handle and drops it on destruction. History snapshots and Play copies restore identity. Imports and duplicates allocate fresh identities recursively.
   - The pure v5 migration starts with FNV-1a64 of the normalized JSON dump after dropping stray entity GUIDs, then assigns consecutive nonzero values in file order. Save once as v6 before referencing a migrated scene from scripts. Editing a legacy document externally can change its generated IDs.
   - The six Sandbox fixtures use explicit family prefixes and append-only creation ordinals (`tests/sandbox_entity.hpp`). Variants share the identities inherited from their base scene. GUID lookup is scoped to the current registry.
2. T002 reads and edits serialized components in the active scene.
   - `entity.get` takes `{"guid":"5354415200000021"}` (16 lowercase hex digits) and returns the GUID and a `components` object keyed by scene component name. Binary payloads use the JSON representation with `bytes` and a null `subtype`.
   - `entity.set` takes e.g. `{"guid":"5354415200000021","component":"Light","value":{"color":[0.25,0.5,1]}}`. Supply a string for `Name` or a nonempty object replacing top-level fields of an existing component. Validate the candidate in a scratch registry before writing. Each change adds one undo step. An unchanged value returns `changed: false` and preserves redo.
   - Reads remain available during brush strokes. Writes wait for the caller to finish the stroke and retry. Terrain and vegetation edits are unavailable in Play.
3. T003 [local pipe](#local-pipe) with a current-user DACL, a server thread that parses and queues, and frame-numbered replies.
4. T004 [editor CLI](../../../docs/setup/toolchain.md#editor-cli). The parser and response checks accept an injected exchange for CPU fixtures. The Windows executable opens one PID-verified connection per invocation, reusing it for frame probes. Scene and Play operations call the existing menu commands. GUID lookup, editor history and the orbit camera are shared with the UI. Log reads use the session ring. Human approval in the T004 session (2026-12-13) keeps ADR-0041 order and defers the live CLI PNG check to T005b. The T004 fixture exercises `capture_view` with a simulated editor.
5. T005 [MCP bridge](../../../docs/setup/toolchain.md#editor-mcp-bridge). The CLI shares its bounded JSON decoder, editor response validation and frame probes with the bridge. One stdio session binds to the first editor PID and releases its pipe between calls. Tool names replace dots with underscores and collisions fail discovery. The bridge owns a temporary path for each capture and returns image content only after success. Human approval in the T005 session (2026-12-14) keeps ADR-0041 order. T005 verifies stdio image content with a fixture and live entity creation and framing. T005b verifies the real viewport image over MCP.
6. T006 scenario mode in the editor (hidden window, fixed size and step, scripted command list with frame stamps, PNG frames, log) and `aurore scenario run`. The [scenario format](../../../tools/aurore_cli/README.md) expands sparse frame records into neutral gaps, runs registry commands before Play, and captures the lit target after submission. A default-off WindowDesc hidden flag skips Win32 display while preserving the swapchain. Replay ignores persisted layout and disables the pipe.
7. T007 numerical pixel comparison (ADR-0040 amended 2026-12-16), Git LFS (`.gitattributes` for `tests/golden/**/*.png`, CI checkout with LFS), the canonical scenes, `aurore golden compare|update`. The [suite](../../../tests/golden/suite.json) drives hidden editors on a scratch Sandbox. Capture the lit or light-count heatmap output at frame 8. Count changed RGB pixels and peak channel error, ignoring opaque alpha. Both limits start at zero after identical repeated runs. Keep logs, actual captures and amplified RGB differences in build output.
8. T008 local checks (ADR-0040 amended 2026-12-17). Select a single case by manifest key for focused comparisons. Keep unfiltered comparisons and explicit updates suite-wide. `/next` uses `live-editor-check` to select and record visual checks by impact. Milestone convergence requires all scenes. CI retains CPU checks.
9. T009 converges M41.

## Local pipe

On Windows the editor logs `\\.\pipe\aurore-editor-<PID>` at startup. Automation defaults to on (`--automation`). Use `--no-automation` to opt out. The single pipe instance rejects remote connections and has one allow entry for the process user's SID. Failure to create it logs a warning and leaves the editor running without automation. See [Windows pipe access rights](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights) and [CreateNamedPipeW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-createnamedpipew).

- One local client at a time. Send one compact UTF-8 [JSON-RPC 2.0 request](https://www.jsonrpc.org/specification#request_object) per LF-terminated line, with the registry command as `method` and optional named `params`. No batches. Omit `id` for a notification with no reply. Limit each direction to 1 MiB per line excluding LF and requests to 64 nested objects/arrays. The server discards an oversized line through LF. Reconnect after 10 seconds of idle I/O.
- The worker queues one request and waits for completion before reading the next. The frame thread dispatches after panels and before ImGui rendering. A minimized window refuses commands. The `capture_view` slot runs after panel `finish_frame` on successful submission and reports failure on skipped frames. T005b supplies the actual capture command.
- Every reply has a top-level `frame` (dispatch frame, or the latest drain count for parsing errors), `id` and either `result` with `status`, `message`, `data` or `error` with `code`, `message`. Parse, envelope, method and parameter errors use -32700, -32600, -32601 and -32602. Size/depth errors use -32000. A response size error can follow execution. Check state before retrying edits.

### PowerShell demo

From the repository root with a built msvc-debug editor and a Vulkan GPU, run this in PowerShell 7. Expect the frame number and the available command names. Close the temporary Sandbox window afterwards.

```powershell
$session = ./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach
$editorId = ($session | Where-Object { $_ -like 'pid=*' }) -replace '^pid='
$pipe = [IO.Pipes.NamedPipeClientStream]::new('.', "aurore-editor-$editorId", 'InOut')
try {
    $pipe.Connect(30000)
    $writer = [IO.StreamWriter]::new($pipe, [Text.UTF8Encoding]::new($false))
    $writer.WriteLine('{"jsonrpc":"2.0","id":1,"method":"commands.list"}')
    $writer.Flush()
    $reply = [IO.StreamReader]::new($pipe).ReadLine() | ConvertFrom-Json
    $reply.frame
    $reply.result.data.commands.name
} finally {
    $pipe.Dispose()
}
```

## Validation protocols

- **V-CPU:** msvc-debug configure and build; `ctest -L editor` and the touched labels; fixture tests for the CLI and the MCP framing with a fake endpoint.
- **V-LIVE:** drive the real editor on a temp copy of `projects/Sandbox` using the UI until the `aurore` tool is available, then use the tool. Require clean Vulkan validation.
- **V-DOC:** check project state, workflow links, CLI examples and agreement between the task, plan, spec and ADR.
- **V-CI:** the per-PR gate; the full matrix before convergence (T009).

## Risks

- The pipe is a new local trust surface: current-user DACL only, bounded message size, no command that runs shell code.
- MCP revisions move fast: keep to `initialize`, `tools/list`, `tools/call` and image content; test the framing against the spec's examples.
- Reference images drift with drivers: numeric limits per scene, an explicit `golden update` with review, never automatic re-baselining.
- Git LFS needs the extension on every clone (Git for Windows ships it; the Mac needs `brew install git-lfs`).

## Moved from 0041 (ADR-0041, 2026-12-13)

These slices run after T005 (the MCP bridge) and before T006 (scenario replay), which needs them:

- T005a uses an injectable `SceneClock` once per non-minimized frame. Fixed time starts at frame zero and uses frame index times step. Play consumes that delta and keeps its interpolated display time, pause and manual step. Copy and stop diagnostics still measure wall time. The sky is authored, while fog and vegetation consume scene time. Both viewport targets and the projection use the requested [render size](../../../docs/setup/toolchain.md#reproducible-editor-frames). The centered display preserves aspect and maps picks to target pixels.
  Human approval in the T005a session (2026-12-14) covers widening the public `TickClock::advance` delta from float to double. With float, five 10 ms frames yielded only two 60 Hz ticks. Keep double precision from the fixed-step option through Play to the accumulator, retaining the existing cap and tick policy.
- T005b [viewport capture](../../../docs/setup/toolchain.md#viewport-capture) reads the selected panel's submitted post-pass image before ImGui scaling and overlays. `Device::read_image_rgba8_sync` accepts a bounded region of a single-layer, single-mip sRGB target in ShaderReadOnly and restores that state. Vulkan shares the private fence and mapped staging buffer with ID picking, growing to the largest read (64 MiB maximum) until device teardown. The editor passes top-down RGBA8 directly to `stb_image_write` and creates a new PNG exclusively. The CLI supplies the path and MCP owns a temporary file.
- T005c [GPU timings](../../../docs/setup/toolchain.md#gpu-pass-timings). Each `ScopedLabel` pairs `CommandList::begin_label` and `end_label`. Vulkan records the first 64 ranges per frame in a query pool per in-flight slot. The scene needs at most 15 ranges plus two for previews. Debug labels work independently of timestamp support. The Renderer tab polls `Device::gpu_timings` before recording and reads the previous submission if complete, otherwise the most recent completed frame. The span lasts until the next poll or render. The slot fence guards collection before reset, without an extra wait. The overlay excludes previews and shows unavailable durations as n/a.

## M41 convergence

The [ledger](tasks.md) records the revisions, tests and live observations. The audit compared [R1–R11](spec.md#requirements) with the implementation and the amended ADR-0040. No unresolved requirement or implementation TODO was found in the automation paths.

| Requirements | Implementation and checks |
| --- | --- |
| R1–R2 · T001–T002 | Registry lookup and scene v6 migration preserve GUIDs across reload, history and Play. Subtree duplication allocates new ones. Entity commands validate a component before recording a single edit. Registry, migration, history and command tests complement the live save and undo checks. |
| R3–R5 · T003–T005 | The pipe restricts access to the local user. Commands run on the editor thread and capture waits for submission. CLI and MCP share command/result handling. Pipe denial and malformed requests have fixtures. T005 and T005b exercised a Codex MCP client, including the deferred T004/T005 PNG checks. |
| R6 · T006 | Hidden replay injects frame actions before simulation and captures after submission. Four runs matched at frames 2 and 12. A bad command stopped at frame 0 before capture. |
| R7–R8 · T007–T008 | Eight LFS references cover lit and diagnostic views. T007 and T008 replace the original FLIP and runner proposals with RGB limits and local checks by impact. [Live editor checks](../../../.agents/procedures/live-editor-check.md) require the entire suite at convergence. CI tests parsing, metrics and LFS headers. |
| R9–R10 · T005a–T005b | Fixed time and render extent are independent of wall time and panel size. The sky uses authored lighting. Bounded post-submit readback produces PNGs. Clock, Play, viewport and readback tests complement the live pixel and CLI/MCP byte comparisons. |
| R11 · T005c | Scoped labels and timestamp queries pair each pass. T005c matched 13 Renderer rows to RenderDoc ranges with two timestamps per range on the vegetation scene. Unsupported durations display as n/a. |

The local results apply to the tested Windows Vulkan setup. A different GPU or driver may affect exact RGB comparisons. UI overlays, unrepresented interactions and service-session rendering remain outside the golden checks ([KI-0001](../../../docs/known-issues.md#ki-0001--local-gpu-coverage-and-ci-limits)). No renderer or performance path changes in T009.

## Human demo

Run from the repository root in PowerShell 7.3+ on a Windows desktop with a Vulkan GPU, validation layers and Git LFS. Use the same shell throughout. The editor runs on temporary copies. Leave the checked-in Sandbox and reference PNGs unchanged.

### Drive the editor

```powershell
git lfs pull
./scripts/dev.ps1 configure
./scripts/dev.ps1 build
$cli = './build/msvc-debug/tools/aurore_cli/aurore.exe'
$session = ./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -FixedStep 0 -Detach
$editorId = ($session | Where-Object { $_ -like 'pid=*' }) -replace '^pid='
$work = ($session | Where-Object { $_ -like 'work=*' }) -replace '^work='
$session
```

Wait for the sky scene to appear. The session prints the project folder, log and PID. A zero step keeps the view still for capture.

```powershell
$created = & $cli --pid $editorId entity create | ConvertFrom-Json
$guid = $created.result.data.guid
$guid
& $cli --pid $editorId camera frame $guid
& $cli --pid $editorId entity get $guid
& $cli --pid $editorId wait-frames 2
& $cli --pid $editorId capture (Join-Path $work 'view.png')
```

Expect a selected entity, a 16-digit hexadecimal GUID, its Transform and a PNG at `$work/view.png`. Open the Renderer tab for [per-pass timings](../../../docs/setup/toolchain.md#gpu-pass-timings).

### Use an MCP agent

Keep the editor open. Connect an agent using the [stdio setup](../../../docs/setup/toolchain.md#editor-mcp-bridge) and the displayed PID. Claude Code can use the project [server configuration](../../../.mcp.json) when only this editor is running. Ask the agent to do the following.

> List Aurore tools. Call create_empty_entity, use the returned GUID in camera_frame and entity_get, then call capture_view without arguments. Show me the GUID, Transform and image. Leave the editor open.

Expect a second entity and an image of the viewport. Disconnect the client and close just this temporary editor.

```powershell
& $cli --pid $editorId run file.quit
Get-Process -Id $editorId -ErrorAction SilentlyContinue | Wait-Process -Timeout 30 -ErrorAction Stop
Select-String -Path "$work/editor.log" -Pattern 'Validation|error|warn|VUID|instance destroyed'
```

Look for `validation=true` and device teardown without validation diagnostics.

### Replay and compare

```powershell
$cli = (Resolve-Path ./build/msvc-debug/tools/aurore_cli/aurore.exe).Path
$work = Join-Path $env:TEMP (New-Guid).Guid
$work
Copy-Item -Recurse projects/Sandbox $work
& $cli scenario run tools/aurore_cli/replay.json --out "$work/run" --project $work --scene "$work/Assets/Scenes/character_course.json"
if ($LASTEXITCODE) {throw 'Replay failed'}
Get-ChildItem "$work/run" -Name
Select-String -Path "$work/run/editor.log" -Pattern 'Validation|error|warn|VUID|instance destroyed'
& $cli golden compare
```

Expect two 1080p PNGs at frames 2 and 12 and a log. The [suite](../../../tools/aurore_cli/README.md#golden-images) renders all eight cases in hidden editors. On the reference setup each reports zero changed pixels and the command exits 0. Check the logs under the reported output directory. Vegetation assets currently warn about unsupported glTF extensions.

### See a regression safely

After the clean comparison, dim the noon sun in a separate temporary copy. This intentionally returns comparison exit code 1 and prints the path to the amplified difference map. It never calls `golden update`.

```powershell
$cli = (Resolve-Path ./build/msvc-debug/tools/aurore_cli/aurore.exe).Path
$demo = Join-Path $env:TEMP (New-Guid).Guid
New-Item -ItemType Directory "$demo/tests","$demo/projects" | Out-Null
Copy-Item -Recurse tests/golden "$demo/tests/golden"
Copy-Item -Recurse projects/Sandbox "$demo/projects/Sandbox"
Push-Location $demo
try {
    $suite = Get-Content tests/golden/suite.json -Raw | ConvertFrom-Json
    $suite.noon.commands += @{
        name = 'entity.set'
        args = @{ guid = '5354415200000021'; component = 'Light'; value = @{ intensity = 25000 } }
    }
    $suite | ConvertTo-Json -Depth 20 | Set-Content tests/golden/suite.json
    $json = & $cli golden compare --scene noon
    $exitCode = $LASTEXITCODE
    $json
    $map = ($json | ConvertFrom-Json).scenes.noon.map
    if ($exitCode -ne 1 -or !$map) { throw 'Expected a noon mismatch' }
    (Resolve-Path $map).Path
} finally {
    Pop-Location
}
```
