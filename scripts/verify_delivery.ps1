<#
.SYNOPSIS
  Offline-safe read-only check of a task PR's delivery (ADR-0015): MERGED at the
  reviewed head, successful pull_request CI on that head, branch cleaned up.
.EXAMPLE
  pwsh -NoProfile -File scripts/verify_delivery.ps1 -Pr 162 -Json
#>
param(
    [Parameter(Mandatory)][int]$Pr,
    [switch]$Json
)
$ErrorActionPreference = 'Stop'
$pv = gh pr view $Pr --json state,headRefOid,headRefName,mergeCommit | ConvertFrom-Json
$head = $pv.headRefOid
$merge = $pv.mergeCommit.oid
$problems = @()
if ($pv.state -ne 'MERGED') { $problems += "PR state is $($pv.state)" }
$secondParent = $null
if ($merge) {
    $secondParent = (git rev-parse "$merge^2" 2>$null)
    if ($secondParent -ne $head) { $problems += "merge second parent $secondParent != reviewed head $head" }
}
$runs = gh run list --commit $head --event pull_request --json databaseId,workflowName,conclusion | ConvertFrom-Json
$ok = @($runs | Where-Object { $_.conclusion -eq 'success' })
if ($ok.Count -eq 0) { $problems += "no successful pull_request run on $head" }
$remote = git ls-remote --heads origin $pv.headRefName
if ($remote) { $problems += "remote branch $($pv.headRefName) still exists" }
$local = git branch --list $pv.headRefName
if ($local) { $problems += "local branch $($pv.headRefName) still exists" }
$result = [ordered]@{
    pr = $Pr; state = $pv.state; reviewedHead = $head; mergeCommit = $merge
    runs = @($ok | ForEach-Object { "$($_.databaseId) $($_.workflowName) $($_.conclusion)" })
    delivered = ($problems.Count -eq 0); problems = $problems
}
if ($Json) { $result | ConvertTo-Json -Depth 4 } else { $result }
if ($problems.Count -ne 0) { exit 1 }
