#Requires -Version 7.2
[CmdletBinding()]
param()

# Fixture tests for scripts/dispatch_full_ci.ps1 with a fake `gh` (AURORE_GH) that
# returns canned run lists and records calls. No network or GitHub access.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$dispatcher = Join-Path $PSScriptRoot 'dispatch_full_ci.ps1'
$root = Join-Path ([System.IO.Path]::GetTempPath()) ('aurore-dispatch-' + [guid]::NewGuid().ToString('N'))
$failures = [System.Collections.Generic.List[string]]::new()
$passed = 0

$fakeGh = @'
$calls = $env:AURORE_FAKE_CALLS
Add-Content -LiteralPath $calls -Value ($args -join ' ')
# The real gh writes its notices and errors to stderr.
if ($env:AURORE_FAKE_STDERR) { [Console]::Error.WriteLine($env:AURORE_FAKE_STDERR) }
switch -Regex ("$($args[0]) $($args[1])") {
  '^api repos' { 'aaaa1111' }
  '^run list' { Get-Content -Raw $env:AURORE_FAKE_RUNS }
  '^workflow run' { if ($env:AURORE_FAKE_STDERR -like 'HTTP*') { exit 1 }; 'dispatched' }
  default { exit 3 }
}
'@

function Invoke-Case([string]$Name, [object[]]$Runs, [string]$Stderr = '') {
    $dir = Join-Path $root $Name
    [void](New-Item -ItemType Directory -Force $dir)
    $gh = Join-Path $dir 'gh.ps1'; Set-Content $gh $fakeGh
    $runsPath = Join-Path $dir 'runs.json'; Set-Content $runsPath (ConvertTo-Json -InputObject @($Runs) -Depth 4)
    $calls = Join-Path $dir 'calls.txt'; Set-Content $calls ''
    $env:AURORE_GH = $gh; $env:AURORE_FAKE_RUNS = $runsPath; $env:AURORE_FAKE_CALLS = $calls; $env:AURORE_FAKE_STDERR = $Stderr
    $out = & pwsh -NoProfile -File $dispatcher -Root $dir -Attempts 1 2>&1
    [pscustomobject]@{ Code = $LASTEXITCODE; Text = (@($out) -join "`n"); Calls = (Get-Content -Raw $calls) }
}
function Assert-Case([string]$Name, [scriptblock]$Body) {
    try { & $Body; $script:passed++ } catch { $failures.Add("${Name}: $($_.Exception.Message)") }
}
$now = (Get-Date).ToUniversalTime()
function Run([string]$Event, [string]$Status, [string]$Conclusion, [string]$Sha, [double]$HoursAgo) {
    @{ databaseId = 7; event = $Event; status = $Status; conclusion = $Conclusion; headSha = $Sha; createdAt = $now.AddHours(-$HoursAgo).ToString('o') }
}

try {
    Assert-Case 'dispatches when no full run exists' {
        $r = Invoke-Case 'none' @((Run 'pull_request' 'completed' 'success' 'aaaa1111' 1))
        if ($r.Code -ne 0 -or $r.Calls -notmatch 'workflow run CI --ref main') { throw "no dispatch: $($r.Text)" }
    }
    Assert-Case 'skips while a full run is pending' {
        $r = Invoke-Case 'pending' @((Run 'schedule' 'queued' '' 'bbbb2222' 30))
        if ($r.Calls -match 'workflow run') { throw 'dispatched despite a queued run' }
    }
    Assert-Case 'skips when main''s head has a successful full run' {
        $r = Invoke-Case 'onhead' @((Run 'workflow_dispatch' 'completed' 'success' 'aaaa1111' 50))
        if ($r.Calls -match 'workflow run') { throw 'dispatched although the head is covered' }
    }
    Assert-Case 'skips when a recent full run succeeded' {
        $r = Invoke-Case 'recent' @((Run 'schedule' 'completed' 'success' 'cccc3333' 5))
        if ($r.Calls -match 'workflow run') { throw 'dispatched although a recent run succeeded' }
    }
    Assert-Case 'dispatches after an old or failed full run' {
        $r = Invoke-Case 'stale' @((Run 'schedule' 'completed' 'success' 'cccc3333' 30), (Run 'schedule' 'completed' 'failure' 'aaaa1111' 2))
        if ($r.Calls -notmatch 'workflow run CI --ref main') { throw "no dispatch: $($r.Text)" }
    }
    Assert-Case 'stderr of successful gh calls is not parsed' {
        $r = Invoke-Case 'notice' @((Run 'workflow_dispatch' 'completed' 'success' 'aaaa1111' 50)) 'A new release of gh is available'
        if ($r.Code -ne 0 -or $r.Text -notmatch 'main aaaa1111 already has successful full run 7') { throw "unexpected: $($r.Code) $($r.Text)" }
    }
    Assert-Case 'a failed dispatch quotes the stderr of gh' {
        $r = Invoke-Case 'refused' @() 'HTTP 403: Forbidden'
        if ($r.Code -ne 1 -or $r.Text -notmatch 'dispatch failed: HTTP 403: Forbidden') { throw "unexpected: $($r.Code) $($r.Text)" }
    }
}
finally {
    Remove-Item Env:AURORE_GH, Env:AURORE_FAKE_RUNS, Env:AURORE_FAKE_CALLS, Env:AURORE_FAKE_STDERR -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}

Write-Output "Full-CI dispatch fixtures: $passed passed, $($failures.Count) failed"
foreach ($failure in $failures) { Write-Output "FAIL $failure" }
if ($failures.Count -ne 0) { exit 1 }
