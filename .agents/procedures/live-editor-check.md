# Live editor check (Aurore)

Run locally on a real GPU from the repository root: Vulkan on Windows, Metal 4 on a Mac. CI checks the files and CPU behavior. GPU service execution is deferred ([KI-0001](../../docs/known-issues.md#ki-0001--local-gpu-coverage-and-ci-limits)).
Build with `./scripts/dev.ps1 build` (`scripts/dev.sh build` on a Mac) and use a temporary project. The golden commands and `dev.ps1 editor` or `dev.sh editor` copy Sandbox. Never launch the editor directly on the committed project.

## Decide coverage before opening the PR

Follow the behavior and its callers, including indirect effects. Select cases from [suite.json](../../tests/golden/suite.json). Run each affected case on the final code. Use the full suite for shared rendering paths, uncertain visual scope and every milestone convergence, including documentation-only closing tasks.

| Change | Required local check |
| --- | --- |
| Renderer, RHI, shaders, camera, transforms or culling | Compare all affected views. Shared paths require the full suite. |
| Lighting, shadows, atmosphere or fog | Compare affected cases among noon, sunset, fog, clusters, terrain, grass and foliage. |
| Materials, meshes, textures, imports | Compare affected cases such as courtyard and foliage. Check all views for shared decoding or shading. |
| Terrain or vegetation | Compare affected terrain, grass and foliage cases. |
| Physics or animation affecting display | Exercise the moving content in Play and compare affected views. Static images alone cannot prove motion. |
| Editor UI | Exercise the changed interaction in the real editor. Add golden checks for viewport output changes. |
| No visual impact, e.g. documentation or logging only | Skip comparisons outside milestone convergence. Record the reason when impact might be unclear. |

If a case does not cover the feature, add the task-specific live scenario. A passing comparison cannot replace required UI, timing or RenderDoc evidence.

## Compare locally

```powershell
$cli = './build/msvc-debug/tools/aurore_cli/aurore.exe'
$json = & $cli golden compare --scene grass   # omit --scene grass for all cases
$code = $LASTEXITCODE
$result = $json | ConvertFrom-Json
$json
if ($code -ne 0 -or !$result.passed) { throw "Golden comparison failed ($code)" }
foreach ($name in $result.scenes.PSObject.Properties.Name) {
    $log = Join-Path $result.output "$name/editor.log"
    Select-String -LiteralPath $log -Pattern 'VUID|Validation|error|warn' -ErrorAction Stop
}
```

On a Mac, run the cases twice. The first run compares with both sets, the second one reads the shaders' accesses and compares with the Windows set only:

```bash
cli=build/macos-debug/tools/aurore_cli/aurore
$cli golden compare                            # or: --scene grass
MTL_SHADER_VALIDATION=1 $cli golden compare
```

Never run two comparisons at the same time (KI-0029). Both must exit 0. For each `output` folder in the reports, this must print nothing but the known import warnings, and every log must say `validation=true`:

```bash
grep -E '\[(warning|error|critical)\]|Validation' <output>/*/editor.log
```

A change that alters images needs a new set from each host: `golden update` writes only its own. [KI-0029](../../docs/known-issues.md) lists the two cases with a Mac limit above zero.

For `engine/rhi/metal` changes also run the hidden GPU tests ([macos.md](../../docs/setup/macos.md#metal-backend)). For `engine/rhi/vulkan` changes also run the hidden GPU tests, which CTest skips:

```powershell
foreach ($suite in 'aurore_gpu_tests', 'aurore_tests', 'aurore_ui_tests') {
    & "./build/msvc-debug/tests/$suite.exe" "[gpu]"
    if ($LASTEXITCODE) { throw "$suite failed" }
}
```

Check the case names against the intended scope. Review each log through teardown. Require `validation=true`, no validation diagnostics and no unexplained errors or warnings. Inspect failing cases and their `difference.png` before fixing and rerunning. Never update references automatically or loosen thresholds to clear a failure.

## Exercise interactive behavior

Use the [editor CLI](../../docs/setup/toolchain.md#editor-cli) on the PID returned by this invocation. Wait for startup before connecting. For example, run the following in PowerShell, inserting the required interactions before capture.

```powershell
$cli = './build/msvc-debug/tools/aurore_cli/aurore.exe'
$session = ./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach
$editorId = [int](($session -match '^pid=') -replace '^pid=', '' | Select-Object -Last 1)
$work = ($session -match '^work=') -replace '^work=', '' | Select-Object -Last 1
if (!$editorId -or !$work) { throw 'Missing editor session' }
$session
```

```powershell
& $cli --pid $editorId wait-frames 2
& $cli --pid $editorId capture (Join-Path $work 'view.png')
& $cli --pid $editorId logs
& $cli --pid $editorId run file.quit '{"discard":true}' # it works on a copy
if ($LASTEXITCODE) { throw 'Editor quit failed' }
Get-Process -Id $editorId -ErrorAction SilentlyContinue | Wait-Process -Timeout 30 -ErrorAction Stop
Select-String -LiteralPath (Join-Path $work 'editor.log') -Pattern 'VUID|Validation|error|warn'
```

On a Mac, `scripts/dev.sh editor --scene <file> --detach` prints the same `work=`, `log=` and `pid=` lines, and the CLI takes the same commands.

Check each reply and exit status before proceeding. Only close the editor started for this check. Use actual UI interaction when required. `capture` excludes the interface; `capture --window` saves the whole window with its panels. Inspect the complete log after shutdown as above. Leave the temporary run for inspection.

## Record evidence

Record revision, environment, commands, selected cases and rationale, observed results, log paths and any diagnostics in the task ledger. Missing hardware, unavailable interactions or failed checks leave acceptance pending. A screenshot or build alone cannot prove validation.
