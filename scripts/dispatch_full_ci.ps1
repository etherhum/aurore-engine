#Requires -Version 7.2
<#
.SYNOPSIS
  Dispatch the full CI matrix on main when no recent full run covers it (ADR-0039 Decision 5).
.DESCRIPTION
  Run at Windows logon by the task that scripts/register_full_ci_logon_task.ps1
  installs, so the daily full matrix runs "au demarrage du pc".

  It dispatches `gh workflow run CI --ref main` unless one of these holds:
  - a scheduled or manual run on main is already queued or in progress;
  - a successful scheduled or manual run exists for main's current head;
  - a successful scheduled or manual run started less than -MaxAgeHours ago.

  It retries GitHub access for a few minutes, because the network can come up
  after logon. Every decision is appended to build/full-ci-dispatch.log.
  Set AURORE_GH to a substitute `gh` script for tests.
.EXAMPLE
  pwsh -NoProfile -File scripts/dispatch_full_ci.ps1 -DryRun
#>
[CmdletBinding()]
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [int]$MaxAgeHours = 24,
    [int]$Attempts = 10,
    [int]$RetrySeconds = 30,
    [switch]$DryRun
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
Set-Location -LiteralPath $Root

$ghCommand = if ($env:AURORE_GH) { $env:AURORE_GH } else { 'gh' }
$logPath = Join-Path $Root 'build/full-ci-dispatch.log'
function Write-Log([string]$Text) {
    $line = "$((Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')) $Text"
    Write-Output $line
    try {
        [void][System.IO.Directory]::CreateDirectory((Split-Path -Parent $logPath))
        Add-Content -LiteralPath $logPath -Value $line
    } catch { }
}
# Text is stdout alone, safe to parse: gh also writes notices to stderr on success.
# All adds stderr, for error messages.
function Invoke-Gh {
    $output = if ($ghCommand -like '*.ps1') { & pwsh -NoProfile -File $ghCommand @args 2>&1 } else { & $ghCommand @args 2>&1 }
    $code = $LASTEXITCODE
    [pscustomobject]@{
        Code = $code
        Text = (@($output | Where-Object { $_ -isnot [System.Management.Automation.ErrorRecord] }) -join "`n")
        All  = (@($output | ForEach-Object { "$_" }) -join "`n")
    }
}

$head = $null
$runs = $null
for ($attempt = 1; $attempt -le $Attempts; $attempt++) {
    $headCall = Invoke-Gh api 'repos/{owner}/{repo}/commits/main' --jq '.sha'
    $runCall = Invoke-Gh run list --workflow CI --branch main --limit 30 --json 'databaseId,event,status,conclusion,headSha,createdAt'
    if ($headCall.Code -eq 0 -and $runCall.Code -eq 0) {
        $head = $headCall.Text.Trim()
        $runs = @($runCall.Text | ConvertFrom-Json)
        break
    }
    if ($attempt -lt $Attempts) { Start-Sleep -Seconds $RetrySeconds }
}
if (-not $head) { Write-Log 'GitHub unreachable; no dispatch'; exit 1 }

$full = @($runs | Where-Object { $_.event -in @('schedule', 'workflow_dispatch') })
$pending = @($full | Where-Object { $_.status -ne 'completed' })
$onHead = @($full | Where-Object { $_.status -eq 'completed' -and $_.conclusion -eq 'success' -and $_.headSha -eq $head })
$cutoff = (Get-Date).ToUniversalTime().AddHours(-$MaxAgeHours)
$recent = @($full | Where-Object { $_.status -eq 'completed' -and $_.conclusion -eq 'success' -and ([datetime]$_.createdAt).ToUniversalTime() -gt $cutoff })

if ($pending.Count -gt 0) { Write-Log "full run $($pending[0].databaseId) already $($pending[0].status); no dispatch"; exit 0 }
if ($onHead.Count -gt 0) { Write-Log "main $head already has successful full run $($onHead[0].databaseId); no dispatch"; exit 0 }
if ($recent.Count -gt 0) { Write-Log "successful full run $($recent[0].databaseId) is under $MaxAgeHours h old; no dispatch"; exit 0 }
if ($DryRun) { Write-Log "would dispatch the full CI matrix on main $head (dry run)"; exit 0 }
$dispatch = Invoke-Gh workflow run CI --ref main
if ($dispatch.Code -ne 0) { Write-Log "dispatch failed: $($dispatch.All)"; exit 1 }
Write-Log "dispatched the full CI matrix on main $head"
