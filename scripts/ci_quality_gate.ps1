#Requires -Version 7.2
<#
.SYNOPSIS
    The quality-gate decision: accepts a CI run only when every applicable job succeeded.
.DESCRIPTION
    Reads the `needs` context of the quality-gate job (NEEDS_JSON), the base commit of the pull
    request (BASE_SHA) and GitHub's own variables. A required job that is missing, skipped,
    cancelled or failed rejects the run, and so does a job that ran although it does not apply.
    Exits nonzero on rejection. Fixtures: scripts/test_ci_quality_gate.ps1.

    With -ByPlatform, a change that belongs to one host requires the jobs of that host only (ADR-0048,
    Applicability and delivery). ci.yml does not use it before 0047:T016: until then every code change
    requires every job.
#>
[CmdletBinding()]
param(
    [string]$OutputDirectory = 'build/ci-gate',
    [switch]$ByPlatform
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
# The hosts whose changes require each job. The inventory compares the cases of both.
$hosts = [ordered]@{
    'scope' = @('none', 'windows', 'mac', 'both'); 'project-state' = @('none', 'windows', 'mac', 'both')
    'build' = @('windows', 'both'); 'mac' = @('mac', 'both'); 'inventory' = @('both')
    'analysis' = @('windows', 'both'); 'mac-quality' = @('mac', 'both'); 'format-check' = @('windows', 'both')
}
$jobs = @($hosts.Keys)
$failures = [System.Collections.Generic.List[string]]::new()
$rows = [System.Collections.Generic.List[string]]::new()
$rows.Add('## Quality gate')
$rows.Add("Tested commit: $env:GITHUB_SHA; event: $env:GITHUB_EVENT_NAME")
$rows.Add('| Check | Applicability | Actual result |')
$rows.Add('| --- | --- | --- |')
$needs = $env:NEEDS_JSON | ConvertFrom-Json -AsHashtable
foreach ($job in $jobs) {
  if (-not $needs.ContainsKey($job) -or -not $needs[$job].ContainsKey('result')) {
    $failures.Add("Missing dependency result: $job")
  }
}
$outputs = if ($needs.ContainsKey('scope') -and $needs.scope.ContainsKey('outputs')) { $needs.scope.outputs } else { @{} }
$scope = [string]$outputs['scope']
$full = [string]$outputs['full_required']
$mode = [string]$outputs['mode']
$base = [string]$outputs['base']
$tested = [string]$outputs['tested']
$changed = [string]$outputs['changed_paths']
if ($scope -cnotin @('full', 'documentation') -or $full -cnotin @('true', 'false') -or
    ($scope -ceq 'full') -ne ($full -ceq 'true')) {
  $failures.Add('Missing or inconsistent scope/applicability metadata.')
}
$platforms = if ($ByPlatform) { [string]$outputs['platforms'] } elseif ($full -ceq 'false') { 'none' } else { 'both' }
if ($ByPlatform -and ($platforms -cnotin @('none', 'windows', 'mac', 'both') -or ($platforms -ceq 'none') -ne ($scope -ceq 'documentation'))) {
  $failures.Add('Missing or inconsistent platform metadata.')
  $platforms = 'both'
}
if ($tested -cne $env:GITHUB_SHA) { $failures.Add('Scope does not describe this tested commit.') }
if ($changed -cnotmatch '^(?:0|[1-9][0-9]*)$') { $failures.Add('Missing or invalid changed-path count.') }
if ($env:GITHUB_EVENT_NAME -in @('workflow_dispatch', 'schedule')) {
  if ($mode -cne 'manual-full' -or $scope -cne 'full' -or $full -cne 'true') {
    $failures.Add('Manual and scheduled runs must require full validation.')
  }
  if ($platforms -cne 'both') { $failures.Add('Manual and scheduled runs must require both platforms.') }
} elseif ($env:GITHUB_EVENT_NAME -eq 'pull_request') {
  if ($mode -cne 'delta' -or $base -cne $env:BASE_SHA) { $failures.Add('Scope does not describe the current PR base-to-tested-merge delta.') }
} else { $failures.Add('Unsupported event.') }
if ($scope -ceq 'documentation' -and ($changed -cnotmatch '^[1-9][0-9]*$')) {
  $failures.Add('Empty or invalid comparison cannot be documentation-only.')
}
foreach ($job in $jobs) {
  $actual = if ($needs.ContainsKey($job) -and $needs[$job].ContainsKey('result')) { [string]$needs[$job].result } else { 'missing' }
  $required = $hosts[$job] -ccontains $platforms
  $applicability = if ($required) { 'required' } else { 'NOT APPLICABLE (not executed)' }
  $rows.Add("| $job | $applicability | $actual |")
  $expected = if ($required) { 'success' } else { 'skipped' }
  if ($actual -cne $expected) { $failures.Add("${job}: expected $expected, observed $actual") }
}
# GitHub's build dependency is the aggregate of all matrix jobs;
# fail-fast:false preserves every result and any failure blocks success.
$rows.Add("Scope: $scope; mode: $mode; base: $base; changed paths: $changed; platforms: $platforms")
$presets = if ($env:GITHUB_EVENT_NAME -eq 'pull_request') { 'msvc-debug and clang-asan (per PR; the full matrix runs daily and before convergence, ADR-0039)' } else { 'msvc-debug, msvc-release, clang-release, clang-asan and clang-ubsan (full matrix)' }
$macPresets = if ($env:GITHUB_EVENT_NAME -eq 'pull_request') { 'macos-debug and macos-asan' } else { 'macos-debug, macos-release and macos-asan' }
$rows.Add("Build applicability covers $presets; mac covers $macPresets; clang-debug is local-only (ADR-0014 2026-12-03).")
$passed = $failures.Count -eq 0
$rows.Add("Gate accepted: $passed")
foreach ($failure in $failures) { $rows.Add("REJECTED: $failure") }
$proof = [ordered]@{ tested = $env:GITHUB_SHA; event = $env:GITHUB_EVENT_NAME; accepted = $passed; dependencies = $needs; errors = $failures.ToArray() }
$proof | ConvertTo-Json -Depth 10 | Out-File -FilePath (Join-Path $OutputDirectory 'gate.json') -Encoding utf8
$summary = $rows -join "`n"
$summary | Out-File -FilePath (Join-Path $OutputDirectory 'gate.md') -Encoding utf8
$summary | Out-File -FilePath $env:GITHUB_STEP_SUMMARY -Append -Encoding utf8
Write-Host $summary
if (-not $passed) { throw 'Quality gate rejected missing, failed, cancelled or inconsistent applicable checks.' }
