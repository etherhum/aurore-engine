#Requires -Version 7.2
<#
.SYNOPSIS
    Fixtures for ci_quality_gate.ps1: which CI results the protected gate accepts and rejects.
.DESCRIPTION
    Runs the real script on made-up `needs` contexts, and checks that ci.yml gives the gate every
    job the script requires. The cases run in this process; one accepted and one rejected run also
    check the exit code of a process of its own.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$gate = Join-Path $PSScriptRoot 'ci_quality_gate.ps1'
$output = Join-Path ([IO.Path]::GetTempPath()) "aurore-gate-fixture-$PID"
$tested = 'a' * 40
$base = 'b' * 40
$codeJobs = @('build', 'mac', 'inventory', 'analysis', 'mac-quality', 'format-check')
$jobs = @('project-state') + $codeJobs
# The jobs that a change of each platform must run (ADR-0048), written out independently of the gate.
$hostJobs = @{ none = @(); windows = @('build', 'analysis', 'format-check'); mac = @('mac', 'mac-quality'); both = $codeJobs }
$passed = 0
$failed = 0

# A run in which everything went well: a code change, or a documentation-only change.
function New-Needs([string]$Scope = 'full', [string]$Mode = 'delta', [string]$Platforms) {
    $full = $Scope -eq 'full'
    if (-not $Platforms) { $Platforms = if ($full) { 'both' } else { 'none' } }
    $run = $hostJobs[$Platforms]
    $needs = @{ scope = @{ result = 'success'; outputs = @{
        scope = $Scope; full_required = "$full".ToLowerInvariant(); mode = $Mode
        base = $(if ($Mode -eq 'delta') { $base } else { '' }); tested = $tested; changed_paths = '3'
        platforms = $Platforms } } }
    foreach ($job in $jobs) {
        $needs[$job] = @{ result = $(if ($job -cin $run -or $job -eq 'project-state') { 'success' } else { 'skipped' }); outputs = @{} }
    }
    return $needs
}

# Records one case. An empty -Rejection means that the gate must accept.
$cases = [Collections.Generic.List[object]]::new()
function Assert-Gate([string]$Name, [hashtable]$Needs, [string]$Rejection, [string]$GitHubEvent = 'pull_request', [switch]$ByPlatform) {
    $cases.Add([pscustomobject]@{ Name = $Name; Rejection = $Rejection; Directory = Join-Path $output $cases.Count; ByPlatform = [bool]$ByPlatform
        Environment = @{ NEEDS_JSON = ($Needs | ConvertTo-Json -Depth 6); BASE_SHA = $base; GITHUB_SHA = $tested
            GITHUB_EVENT_NAME = $GitHubEvent } })
}

New-Item -ItemType Directory -Force -Path $output | Out-Null
try {
    Assert-Gate 'a code change with every job successful' (New-Needs) ''
    Assert-Gate 'a documentation change' (New-Needs 'documentation') ''
    Assert-Gate 'a full scheduled run' (New-Needs 'full' 'manual-full') '' 'schedule'

    foreach ($job in $jobs) {
        foreach ($result in 'skipped', 'cancelled', 'failure') {
            $needs = New-Needs
            $needs[$job].result = $result
            Assert-Gate "$job $result" $needs "${job}: expected success, observed $result"
        }
        $needs = New-Needs
        $needs.Remove($job)
        Assert-Gate "$job missing" $needs "Missing dependency result: $job"
    }
    $needs = New-Needs 'full' 'manual-full'
    $needs.mac.result = 'skipped'
    Assert-Gate 'a scheduled run without the Mac' $needs 'mac: expected success, observed skipped' 'schedule'

    # A job that ran on a documentation change means that the scope and the jobs disagree.
    foreach ($job in $codeJobs) {
        $needs = New-Needs 'documentation'
        $needs[$job].result = 'success'
        Assert-Gate "$job ran on a documentation change" $needs "${job}: expected skipped, observed success"
    }

    $needs = New-Needs
    $needs.scope.result = 'failure'
    $needs.scope.outputs = @{}
    foreach ($job in $codeJobs) { $needs[$job].result = 'skipped' }
    Assert-Gate 'a failed scope job' $needs 'Missing or inconsistent scope/applicability metadata.'
    $needs = New-Needs
    $needs.scope.outputs.tested = 'c' * 40
    Assert-Gate 'the scope of another commit' $needs 'Scope does not describe this tested commit.'
    Assert-Gate 'a partial scheduled run' (New-Needs 'documentation' 'delta') 'Manual and scheduled runs must require full validation.' 'schedule'

    # Before 0047:T016 the active gate requires every job, whatever the platform.
    foreach ($platform in 'windows', 'mac') {
        $skipped = @($codeJobs | Where-Object { $_ -cnotin $hostJobs[$platform] })[0]
        Assert-Gate "the active gate rejects a run of the $platform jobs only" (New-Needs 'full' 'delta' $platform) "${skipped}: expected success, observed skipped"
    }
    # The rules by platform. Every job is tried in every state for every platform.
    foreach ($platform in 'none', 'windows', 'mac', 'both') {
        $scopeName = if ($platform -eq 'none') { 'documentation' } else { 'full' }
        Assert-Gate "$platform change" (New-Needs $scopeName 'delta' $platform) '' -ByPlatform
        foreach ($job in $jobs) {
            $expected = if ($job -eq 'project-state' -or $job -cin $hostJobs[$platform]) { 'success' } else { 'skipped' }
            foreach ($result in @('success', 'skipped', 'cancelled', 'failure') -cne $expected) {
                $needs = New-Needs $scopeName 'delta' $platform
                $needs[$job].result = $result
                Assert-Gate "$platform change, $job $result" $needs "${job}: expected $expected, observed $result" -ByPlatform
            }
            $needs = New-Needs $scopeName 'delta' $platform
            $needs.Remove($job)
            Assert-Gate "$platform change, $job missing" $needs "Missing dependency result: $job" -ByPlatform
        }
        if ($platform -ne 'both') {
            Assert-Gate "a scheduled run of $platform" (New-Needs $scopeName 'manual-full' $platform) 'Manual and scheduled runs must require both platforms.' 'schedule' -ByPlatform
        }
    }
    Assert-Gate 'a full scheduled run by platform' (New-Needs 'full' 'manual-full') '' 'schedule' -ByPlatform
    foreach ($wrong in @(@('full', 'none'), @('full', 'linux'), @('full', 'Mac'), @('full', ' '), @('documentation', 'mac'), @('documentation', 'both'))) {
        $needs = New-Needs $wrong[0]
        $needs.scope.outputs.platforms = $wrong[1].Trim()
        Assert-Gate "a $($wrong[0]) scope with platform '$($wrong[1])'" $needs 'Missing or inconsistent platform metadata.' -ByPlatform
    }
    $needs = New-Needs
    $needs.scope.outputs.Remove('platforms')
    Assert-Gate 'no platform' $needs 'Missing or inconsistent platform metadata.' -ByPlatform
    foreach ($field in 'tested', 'base') {
        $needs = New-Needs 'full' 'delta' 'mac'
        $needs.scope.outputs[$field] = 'c' * 40
        $reason = if ($field -eq 'tested') { 'Scope does not describe this tested commit.' } else { 'Scope does not describe the current PR base-to-tested-merge delta.' }
        Assert-Gate "a mac change with another $field commit" $needs $reason -ByPlatform
    }

    $saved = @{}
    foreach ($key in @($cases[0].Environment.Keys) + 'GITHUB_STEP_SUMMARY') { $saved[$key] = [Environment]::GetEnvironmentVariable($key) }
    try {
        foreach ($case in $cases) {
            foreach ($key in $case.Environment.Keys) { [Environment]::SetEnvironmentVariable($key, $case.Environment[$key]) }
            New-Item -ItemType Directory -Force -Path $case.Directory | Out-Null
            $env:GITHUB_STEP_SUMMARY = Join-Path $case.Directory 'summary.md'
            $rejected = $false
            $text = try { (& $gate -OutputDirectory $case.Directory -ByPlatform:$case.ByPlatform *>&1) -join "`n" }
                catch { $rejected = $true; "$_`n" + (Get-Content -LiteralPath $env:GITHUB_STEP_SUMMARY -Raw -ErrorAction Ignore) }
            $file = Join-Path $case.Directory 'gate.json'
            $proof = if (Test-Path -LiteralPath $file) { Get-Content -LiteralPath $file -Raw | ConvertFrom-Json }
            $good = if (-not $proof) { $false }
                    elseif ($case.Rejection) { $rejected -and -not $proof.accepted -and $text.Contains("REJECTED: $($case.Rejection)") }
                    else { -not $rejected -and $proof.accepted }
            if ($good) { $passed++ } else { $failed++; Write-Host "FAIL $($case.Name) (rejected: $rejected, expected '$($case.Rejection)')`n$text" }
        }
        foreach ($rejection in $false, $true) {
            $case = @($cases | Where-Object { [bool]$_.Rejection -eq $rejection })[0]
            foreach ($key in $case.Environment.Keys) { [Environment]::SetEnvironmentVariable($key, $case.Environment[$key]) }
            & (Get-Process -Id $PID).Path -NoProfile -File $gate -OutputDirectory (Join-Path $output "process-$rejection") *> $null
            if (($LASTEXITCODE -ne 0) -eq $rejection) { $passed++ } else { $failed++; Write-Host "FAIL exit code $LASTEXITCODE for '$($case.Name)'" }
        }
    } finally { foreach ($key in $saved.Keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) } }

    # The gate can only judge the jobs that the workflow gives it.
    $workflow = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../.github/workflows/ci.yml') -Raw
    $listed = [regex]::Match($workflow, '(?m)^    name: quality-gate\r?\n    needs: \[([^\]]+)\]').Groups[1].Value -split ',\s*'
    if (-not (Compare-Object $listed (@('scope') + $jobs))) { $passed++ }
    else { $failed++; Write-Host "FAIL ci.yml: the gate needs '$($listed -join ', ')'" }
} finally { Remove-Item -LiteralPath $output -Recurse -Force }
Write-Host "Quality-gate fixtures: $passed passed, $failed failed"
if ($failed -gt 0) { exit 1 }
