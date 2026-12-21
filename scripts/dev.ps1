#Requires -Version 7
<#
.SYNOPSIS
One entry point to configure, build, test, check and run Aurore from any PowerShell (ADR-0041).

.DESCRIPTION
Enters the x64 Visual Studio developer environment (found with vswhere), sets VCPKG_ROOT and puts
the LLVM tools first on PATH, the way CI does, then runs the command. No agent or human needs to
know vcvarsall.bat, VCPKG_ROOT or the Visual Studio Installer path.

  configure  cmake --preset <Preset> (add -Fresh to reconfigure from scratch)
  build      cmake --build --preset <Preset> [--target <Target>]
  test       ctest --preset <Preset> [-L <Label>] [-R <Filter>]
  format     the clang-format check (verify_quality.ps1 -Check Format)
  tidy       configure and build clang-analysis, then clang-tidy on the files changed against main
             (or on -ChangedPathsFile)
  editor     the msvc-debug editor on a fresh temporary copy of projects/Sandbox, with --log-file;
             -Scene names a scene inside the copy (for example Assets/Scenes/sky_scene.json)
             -FixedStep specifies seconds per frame (0 freezes time), -RenderSize sets WIDTHxHEIGHT,
             -LogLevel sets --log-level (trace, debug, info, warning, error, critical, off)
  shell      prints the environment it would use and exits (a quick self-check)

VCPKG_ROOT: AURORE_VCPKG_ROOT when set, else the VCPKG_ROOT the caller had before vcvars, else
C:\vcpkg. vcvars may set its own bundled vcpkg; it is always replaced.

.EXAMPLE
./scripts/dev.ps1 build
./scripts/dev.ps1 test -Label editor
./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidateSet('configure', 'build', 'test', 'format', 'tidy', 'editor', 'shell')]
    [string]$Command,
    [string]$Preset = 'msvc-debug',
    [string]$Target,
    [string]$Label,
    [string]$Filter,
    [string]$Scene,
    [ValidateRange(0.0, 0.25)]
    [double]$FixedStep,
    [ValidatePattern('^[0-9]+x[0-9]+$')]
    [string]$RenderSize,
    # editor: the runtime log level (--log-level).
    [ValidateSet('trace', 'debug', 'info', 'warning', 'error', 'critical', 'off')]
    [string]$LogLevel,
    [string]$ChangedPathsFile,
    [switch]$Fresh,
    # editor: return at once with the process id instead of waiting for the editor to close.
    [switch]$Detach
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$repoRoot = Split-Path $PSScriptRoot -Parent
Set-Location $repoRoot

function Get-VcpkgRoot {
    foreach ($candidate in @($env:AURORE_VCPKG_ROOT, $env:VCPKG_ROOT, 'C:\vcpkg')) {
        if ($candidate -and (Test-Path -LiteralPath (Join-Path $candidate 'vcpkg.exe') -PathType Leaf)) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    throw 'vcpkg was not found: set AURORE_VCPKG_ROOT (or VCPKG_ROOT) to the vcpkg checkout. See docs/setup/windows.md.'
}

# Imports vcvarsall's x64 environment into this process (once).
function Enter-DeveloperEnvironment {
    if ($env:AURORE_DEV_ENV -eq '1') { return }
    $vcpkgRoot = Get-VcpkgRoot
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) { throw "vswhere was not found at $vswhere." }
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($LASTEXITCODE -ne 0 -or -not $vsPath) { throw 'The MSVC x64 workload was not found (vswhere).' }
    $vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvarsall.bat'
    if (-not (Test-Path -LiteralPath $vcvars -PathType Leaf)) { throw "Missing $vcvars." }
    # vcvarsall itself calls vswhere through PATH.
    $installer = Split-Path $vswhere -Parent
    $lines = & cmd.exe /d /c "set `"PATH=$installer;%PATH%`" && `"$vcvars`" x64 >nul && set"
    if ($LASTEXITCODE -ne 0) { throw "vcvarsall.bat x64 failed ($LASTEXITCODE)." }
    foreach ($line in $lines) {
        $equals = $line.IndexOf('=')
        if ($equals -gt 0) { Set-Item -LiteralPath "env:$($line.Substring(0, $equals))" -Value $line.Substring($equals + 1) }
    }
    $env:VCPKG_ROOT = $vcpkgRoot
    $clang = Get-Command clang-cl -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($clang) { $env:PATH = (Split-Path $clang.Source -Parent) + ';' + $env:PATH }
    $env:AURORE_DEV_ENV = '1'
}

# clang-asan: the configured compiler's ASan runtime must come before the MSVC bin directory, which
# ships another DLL of the same name (docs/setup/toolchain.md).
function Add-AsanRuntime([string]$PresetName) {
    if ($PresetName -ne 'clang-asan') { return }
    $cache = Join-Path $repoRoot 'build/clang-asan/CMakeCache.txt'
    if (-not (Test-Path -LiteralPath $cache)) { return }
    $entry = @(Select-String -LiteralPath $cache -Pattern '^CMAKE_CXX_COMPILER:(?:FILEPATH|STRING|UNINITIALIZED)=(.+)$')
    if ($entry.Count -ne 1) { throw 'Cannot read the configured ASan compiler.' }
    $resource = @(& $entry[0].Matches[0].Groups[1].Value /clang:-print-resource-dir)
    if ($LASTEXITCODE -ne 0 -or $resource.Count -ne 1) { throw 'Cannot locate the ASan runtime.' }
    $env:PATH = (Join-Path $resource[0].Trim() 'lib/windows') + ';' + $env:PATH
}

function Invoke-Checked([string]$Name, [scriptblock]$Block) {
    & $Block
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE." }
}

Enter-DeveloperEnvironment
Add-AsanRuntime $Preset

switch ($Command) {
    'shell' {
        $cl = Get-Command cl -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        $clang = Get-Command clang-cl -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        "VCPKG_ROOT=$env:VCPKG_ROOT"
        "cl=$(if ($cl) { $cl.Source } else { 'missing' })"
        "clang-cl=$(if ($clang) { $clang.Source } else { 'missing' })"
        "VSCMD_VER=$env:VSCMD_VER"
    }
    'configure' {
        $arguments = @('--preset', $Preset)
        if ($Fresh) { $arguments = @('--fresh') + $arguments }
        Invoke-Checked 'configure' { cmake @arguments }
    }
    'build' {
        $arguments = @('--build', '--preset', $Preset)
        if ($Target) { $arguments += @('--target', $Target) }
        Invoke-Checked 'build' { cmake @arguments }
    }
    'test' {
        $arguments = @('--preset', $Preset, '--output-on-failure', '-j', [string][Environment]::ProcessorCount)
        if ($Label) { $arguments += @('-L', $Label) }
        if ($Filter) { $arguments += @('-R', $Filter) }
        Invoke-Checked 'test' { ctest @arguments }
    }
    'format' {
        Invoke-Checked 'format' { pwsh -NoProfile -File scripts/verify_quality.ps1 -Check Format }
    }
    'tidy' {
        Invoke-Checked 'configure clang-analysis' { cmake --preset clang-analysis }
        Invoke-Checked 'build clang-analysis' { cmake --build --preset clang-analysis }
        $changed = $ChangedPathsFile
        if (-not $changed) {
            $changed = Join-Path ([IO.Path]::GetTempPath()) 'aurore-tidy-changed.txt'
            $base = (git merge-base HEAD origin/main).Trim()
            if ($LASTEXITCODE -ne 0) { throw 'Cannot find the merge base with origin/main.' }
            git diff --name-only $base | Set-Content -LiteralPath $changed
        }
        Invoke-Checked 'tidy' { pwsh -NoProfile -File scripts/verify_quality.ps1 -Check Tidy -ChangedPathsFile $changed }
    }
    'editor' {
        $exe = Join-Path $repoRoot 'build/msvc-debug/editor/aurore_editor.exe'
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Build the editor first: ./scripts/dev.ps1 build' }
        # Never the committed project: imports and imgui.ini write into it (AGENTS.md section 14).
        $work = Join-Path ([IO.Path]::GetTempPath()) ('aurore-live-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
        Copy-Item -Recurse -LiteralPath (Join-Path $repoRoot 'projects/Sandbox') -Destination (Join-Path $work 'Sandbox')
        $project = Join-Path $work 'Sandbox'
        $log = Join-Path $work 'editor.log'
        $arguments = @('--project', "`"$project`"", '--log-file', "`"$log`"")
        if ($Scene) { $arguments += @('--scene', "`"$(Join-Path $project $Scene)`"") }
        if ($PSBoundParameters.ContainsKey('FixedStep')) {
            $arguments += @('--fixed-step', $FixedStep.ToString('R', [Globalization.CultureInfo]::InvariantCulture))
        }
        if ($RenderSize) { $arguments += @('--render-size', $RenderSize) }
        if ($LogLevel) { $arguments += @('--log-level', $LogLevel.ToLowerInvariant()) }
        "work=$work"
        "log=$log"
        if ($Detach) {
            # A process created through WMI inherits none of this shell's handles, so a caller that
            # captures this script's output is not held open until the editor exits.
            $created = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{
                CommandLine = "`"$exe`" $($arguments -join ' ')"; CurrentDirectory = $work }
            if ($created.ReturnValue -ne 0) { throw "The editor could not be started ($($created.ReturnValue))." }
            "pid=$($created.ProcessId)"
            return
        }
        $process = Start-Process -FilePath $exe -ArgumentList $arguments -WorkingDirectory $work -PassThru `
            -RedirectStandardOutput (Join-Path $work 'stdout.log') -RedirectStandardError (Join-Path $work 'stderr.log')
        "pid=$($process.Id)"
        if (-not $Detach) {
            $process.WaitForExit()
            "exit=$($process.ExitCode)"
            $problems = @(Select-String -LiteralPath $log -Pattern 'VUID|Validation Error|\[error\]' -ErrorAction SilentlyContinue)
            "problems=$($problems.Count)"
            $problems | Select-Object -First 20 | ForEach-Object { $_.Line }
            if ($process.ExitCode -ne 0) { exit $process.ExitCode }
        }
    }
}
