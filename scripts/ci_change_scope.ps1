#Requires -Version 7.2
<#
.SYNOPSIS
    Classifies the complete base-to-tested-commit delta for final CI.
.DESCRIPTION
    Only explicitly allowlisted regular, non-executable documentation/evidence
    is documentation-only. Renames are inspected as deletion plus addition.
    Empty comparisons require full CI; invalid Git inputs exit 1. -Full is the
    manual-dispatch mode, not a way to reuse prior statuses.

    `platforms` names the hosts whose checks the change needs: none (documentation), windows, mac or
    both. Only the implementation files of Get-PathPlatform belong to one host; documentation may
    accompany them. Shared headers, build rules, CI, policy, scripts and unknown paths need both
    (ADR-0048, Applicability and delivery). JSON is emitted on
    stdout and optionally retained at OutputPath; successful scope outputs may
    also be appended to GitHubOutputPath.
#>
[CmdletBinding(DefaultParameterSetName = 'Delta')]
param(
    [string]$Root = (Split-Path $PSScriptRoot -Parent),
    [Parameter(Mandatory, ParameterSetName = 'Delta')]
    [AllowEmptyString()]
    [string]$BaseRef,
    [AllowEmptyString()]
    [string]$TestedRef = 'HEAD',
    [Parameter(Mandatory, ParameterSetName = 'Full')]
    [switch]$Full,
    [string]$OutputPath,
    [string]$GitHubOutputPath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

function Invoke-ScopeGit([string[]]$Arguments) {
    $start = [System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName = (Get-Command git -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.StandardOutputEncoding = [System.Text.UTF8Encoding]::new($false, $true)
    $start.ArgumentList.Add('-C')
    $start.ArgumentList.Add($Root)
    foreach ($argument in $Arguments) { $start.ArgumentList.Add($argument) }
    $process = [System.Diagnostics.Process]::new()
    $process.StartInfo = $start
    try {
        if (-not $process.Start()) { throw 'Cannot start native Git.' }
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $process.WaitForExit()
        $text = $stdout.GetAwaiter().GetResult()
        $errorText = $stderr.GetAwaiter().GetResult()
        if ($process.ExitCode -ne 0) { throw "Git exited $($process.ExitCode): $errorText" }
        return $text
    } finally { $process.Dispose() }
}

function Resolve-ScopeCommit([string]$Ref) {
    if ([string]::IsNullOrWhiteSpace($Ref)) { throw 'A non-empty commit reference is required.' }
    $resolved = (Invoke-ScopeGit @('rev-parse', '--verify', '--end-of-options', "${Ref}^{commit}")).Trim()
    if ($resolved -cnotmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') { throw 'Git returned an invalid commit identifier.' }
    return $resolved
}

function Test-DocumentationPath([string]$Path) {
    # Keep policy/instructions full even if nested below an allowlisted tree.
    if ($Path -match '(?:^|/)(?:AGENTS|OMP|CLAUDE|GEMINI)\.md$') { return $false }
    if ($Path -match '[\x00-\x1f\x7f\\]' -or $Path -match '(?:^|/)\.{1,2}(?:/|$)') { return $false }
    return (
        $Path -cmatch '^(?:PROJECT_STATUS|MILESTONES|FEATURES|ROADMAP|README)\.md$' -or
        $Path -cmatch '^docs/(?:[^/]+/)*[^/]+\.md$' -or
        $Path -cmatch '^\.specify/specs/[0-9]{4}-[a-z0-9-]+/(?:spec|plan|tasks|research)\.md$' -or
        $Path -cmatch '^\.specify/specs/[0-9]{4}-[a-z0-9-]+/(?:ci-evidence-[0-9]+|validation-evidence(?:-t[0-9]+[a-z]?)?-[0-9]{4}-[0-9]{2}-[0-9]{2})\.zip$' -or
        $Path -cmatch '^docs/performance/renderdoc/[^/]+\.(?:png|rdc)$'
    )
}

# The host that alone compiles this file, or 'both'. A file belongs here only if its name or directory
# says so and no target of the other host reads it. The [gpu] tests stay shared: M47 runs them on Metal.
function Get-PathPlatform([string]$Path) {
    if ($Path -match '[\x00-\x1f\x7f]') { return 'both' }
    if ($Path -cmatch '^engine/platform/src/win32_[a-z0-9_]+\.[ch]pp$' -or
        $Path -cmatch '^engine/platform/win32/include/aurore/platform/[a-z0-9_]+\.hpp$' -or
        $Path -cmatch '^engine/rhi/vulkan/src/[a-z0-9_]+\.[ch]pp$' -or
        $Path -cmatch '^(?:editor|engine/shader_system/src|tools/aurore_cli)/[a-z0-9_]+_win32\.[ch]pp$' -or
        $Path -cmatch '^tests/test_(?:automation_pipe|deletion_queue|gpu_timestamps|upload_service|vulkan_readback|vulkan_translation)\.cpp$' -or
        $Path -cmatch '^tests/vulkan_upload_bench\.hpp$') {
        return 'windows'
    }
    if ($Path -cmatch '^engine/platform/mac/src/[a-z0-9_]+\.(?:[ch]pp|mm)$' -or
        $Path -cmatch '^engine/platform/mac/include/aurore/platform/[a-z0-9_]+\.hpp$' -or
        $Path -cmatch '^engine/rhi/metal/src/[a-z0-9_]+\.(?:[ch]pp|mm)$' -or
        $Path -cmatch '^(?:editor|engine/shader_system/src|tools/aurore_cli)/[a-z0-9_]+_mac\.[ch]pp$' -or
        $Path -cmatch '^editor/automation_socket\.[ch]pp$' -or
        $Path -cmatch '^engine/shader_system/src/host_process_posix\.cpp$' -or
        $Path -cmatch '^samples/mac_platform_demo/main\.cpp$' -or
        $Path -cmatch '^tests/mac_(?:dialog|window)_driver\.(?:hpp|mm)$' -or
        $Path -cmatch '^tests/test_(?:automation_socket|mac_file_dialog|metal_device|metal_library|metal_resources|metal_validation|metal_window|sdl_events|sdl_window)\.cpp$') {
        return 'mac'
    }
    return 'both'
}

$result = [ordered]@{
    schemaVersion = 1
    valid = $false
    mode = if ($Full) { 'manual-full' } else { 'delta' }
    scope = 'invalid'
    fullRequired = $true
    platforms = 'both'
    base = $null
    tested = $null
    changedPaths = 0
    reasons = @()
    changes = @()
    errors = @()
}
$exitCode = 0
try {
    $result.tested = Resolve-ScopeCommit $TestedRef
    if ($Full) {
        $result.scope = 'full'
        $result.reasons = @('Manual dispatch requires all checks.')
    } else {
        $result.base = Resolve-ScopeCommit $BaseRef
        # No rename detection: both the old and new paths/modes remain visible.
        $raw = Invoke-ScopeGit @('diff', '--raw', '-z', '--no-abbrev', '--no-renames', '--no-relative', '--ignore-submodules=none', '--no-ext-diff', '--no-textconv', $result.base, $result.tested, '--')
        $changes = [System.Collections.Generic.List[object]]::new()
        $reasons = [System.Collections.Generic.List[string]]::new()
        if ($raw.Length -eq 0) {
            $reasons.Add('Empty comparison requires full CI; no documentation-only proof exists.')
        } else {
            $tokens = $raw.Split([char]0)
            if ($tokens[-1] -cne '' -or ($tokens.Length % 2) -ne 1) { throw 'Malformed native Git delta.' }
            for ($index = 0; $index -lt $tokens.Length - 1; $index += 2) {
                if ($tokens[$index] -cnotmatch '^:([0-7]{6}) ([0-7]{6}) [0-9a-f]+ [0-9a-f]+ ([AMDT])$') {
                    throw "Unsupported native Git delta entry: $($tokens[$index])"
                }
                $oldMode = $Matches[1]
                $newMode = $Matches[2]
                $status = $Matches[3]
                $path = $tokens[$index + 1]
                if ([string]::IsNullOrEmpty($path)) { throw 'Git returned an empty changed path.' }
                $regular = $oldMode -in @('000000', '100644') -and $newMode -in @('000000', '100644')
                $allowlisted = Test-DocumentationPath $path
                $documentation = $regular -and $allowlisted
                $platform = if ($documentation) { 'none' } elseif ($regular) { Get-PathPlatform $path } else { 'both' }
                $changes.Add([ordered]@{ path = $path; status = $status; oldMode = $oldMode; newMode = $newMode; documentation = $documentation; platform = $platform })
                if (-not $documentation) {
                    $reason = if (-not $regular) { 'executable/symlink/nonregular mode' } else { 'outside documentation/evidence allowlist' }
                    $reasons.Add("${path}: $reason")
                }
            }
        }
        $result.changedPaths = $changes.Count
        $result.changes = $changes.ToArray()
        $result.fullRequired = $reasons.Count -gt 0
        $result.scope = if ($result.fullRequired) { 'full' } else { 'documentation' }
        $needed = @($changes | ForEach-Object { $_.platform } | Where-Object { $_ -cne 'none' } | Select-Object -Unique)
        $result.platforms = if (-not $result.fullRequired) { 'none' } elseif ($needed.Count -eq 1) { $needed[0] } else { 'both' }
        $result.reasons = if ($result.fullRequired) { $reasons.ToArray() } else { @('Every changed old/new path is allowlisted regular non-executable documentation/evidence.') }
    }
    $result.valid = $true
} catch {
    $result.errors = @($_.Exception.Message)
    $exitCode = 1
}
$json = $result | ConvertTo-Json -Depth 8
try {
    if ($OutputPath) {
        $parent = Split-Path -Parent ([System.IO.Path]::GetFullPath($OutputPath))
        [void][System.IO.Directory]::CreateDirectory($parent)
        [System.IO.File]::WriteAllText($OutputPath, $json + "`n")
    }
    if ($exitCode -eq 0 -and $GitHubOutputPath) {
        $outputs = "scope=$($result.scope)`nfull_required=$($result.fullRequired.ToString().ToLowerInvariant())`nbase=$($result.base)`ntested=$($result.tested)`nchanged_paths=$($result.changedPaths)`nmode=$($result.mode)`nplatforms=$($result.platforms)`n"
        [System.IO.File]::AppendAllText($GitHubOutputPath, $outputs)
    }
} catch {
    Write-Error -ErrorAction Continue "Cannot retain scope outputs: $($_.Exception.Message)"
    $exitCode = 1
}
Write-Output $json
exit $exitCode
