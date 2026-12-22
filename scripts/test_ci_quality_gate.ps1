#Requires -Version 7.2
<#
.SYNOPSIS
    Fixtures for ci_quality_gate.ps1: which CI results the protected gate accepts and rejects.
.DESCRIPTION
    Runs the real script on made-up `needs` contexts, and checks that ci.yml gives the gate every
    job the script requires.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$gate = Join-Path $PSScriptRoot 'ci_quality_gate.ps1'
$output = Join-Path ([IO.Path]::GetTempPath()) "aurore-gate-fixture-$PID"
$tested = 'a' * 40
$base = 'b' * 40
$jobs = @('project-state', 'build', 'mac', 'analysis', 'format-check')
$codeJobs = @('build', 'mac', 'analysis', 'format-check')
$passed = 0
$failed = 0

# A run in which everything went well: a code change, or a documentation-only change.
function New-Needs([string]$Scope = 'full', [string]$Mode = 'delta') {
    $full = $Scope -eq 'full'
    $needs = @{ scope = @{ result = 'success'; outputs = @{
        scope = $Scope; full_required = "$full".ToLowerInvariant(); mode = $Mode
        base = $(if ($Mode -eq 'delta') { $base } else { '' }); tested = $tested; changed_paths = '3' } } }
    foreach ($job in $jobs) {
        $needs[$job] = @{ result = $(if ($full -or $job -eq 'project-state') { 'success' } else { 'skipped' }); outputs = @{} }
    }
    return $needs
}

# An empty -Rejection means that the gate must accept.
function Assert-Gate([string]$Name, [hashtable]$Needs, [string]$Rejection, [string]$GitHubEvent = 'pull_request') {
    $saved = @{}
    $variables = @{ NEEDS_JSON = ($Needs | ConvertTo-Json -Depth 6); BASE_SHA = $base; GITHUB_SHA = $tested
        GITHUB_EVENT_NAME = $GitHubEvent; GITHUB_STEP_SUMMARY = (Join-Path $output 'summary.md') }
    foreach ($key in $variables.Keys) {
        $saved[$key] = [Environment]::GetEnvironmentVariable($key)
        [Environment]::SetEnvironmentVariable($key, $variables[$key])
    }
    try {
        $text = @(& (Get-Process -Id $PID).Path -NoProfile -File $gate -OutputDirectory $output 2>&1) -join "`n"
        $code = $LASTEXITCODE
    } finally { foreach ($key in $saved.Keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) } }
    $proof = Get-Content -LiteralPath (Join-Path $output 'gate.json') -Raw | ConvertFrom-Json
    $good = if ($Rejection) { $code -ne 0 -and -not $proof.accepted -and $text.Contains("REJECTED: $Rejection") }
            else { $code -eq 0 -and $proof.accepted }
    if ($good) { $script:passed++ }
    else { $script:failed++; Write-Host "FAIL $Name (exit $code, expected '$Rejection')`n$text" }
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

    # The gate can only judge the jobs that the workflow gives it.
    $workflow = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../.github/workflows/ci.yml') -Raw
    $listed = [regex]::Match($workflow, '(?m)^    name: quality-gate\r?\n    needs: \[([^\]]+)\]').Groups[1].Value -split ',\s*'
    if (-not (Compare-Object $listed (@('scope') + $jobs))) { $passed++ }
    else { $failed++; Write-Host "FAIL ci.yml: the gate needs '$($listed -join ', ')'" }
} finally { Remove-Item -LiteralPath $output -Recurse -Force }
Write-Host "Quality-gate fixtures: $passed passed, $failed failed"
if ($failed -gt 0) { exit 1 }
