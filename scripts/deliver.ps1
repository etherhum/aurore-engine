#Requires -Version 7.2
<#
.SYNOPSIS
  Deliver the current task branch through its own PR (ADR-0039 Decision 2).
.DESCRIPTION
  Runs the protected delivery flow in one command:
  1. Refuses unless HEAD is a clean, committed task branch (never main).
  2. Runs the offline state checker (-CheckTracked); inconsistent state blocks.
  3. Pushes once (never forced) and creates the PR Ready, or reuses the open one
     (marking a draft Ready).
  4. Waits until GitHub reports the pushed head on the PR.
  5. Waits for that exact head's newest `quality-gate` check run.
  6. Merges with `--match-head-commit <head> --delete-branch`.
  7. Observes MERGED and the remote branch's deletion, then fast-forwards main
     and deletes the local branch with `git branch -d`.

  Steps 3 and 7 also delete the CI caches that no later run can use, so that those of
  main stay under the repository quota (ADR-0050 amendment of 2026-12-27). A failure
  there is only reported.

  The next task may start in the same checkout while steps 5 and 6 wait (ADR-0039
  amendment of 2026-12-23). Step 7 then leaves the new branch and its changes alone.
  A branch that starts from another open PR is refused until that PR has merged and
  origin/main is merged into the branch.

  With -Prepare it stops after step 3, creating the PR as a draft (no CI run) and
  printing its number, so the ledger's `PR:` line can be committed before the real
  run; the next plain invocation pushes that commit, marks the PR Ready and goes on.

  A failed or cancelled `quality-gate` stops with exit code 2: fix, commit and run
  again; statuses are never copied. Set AURORE_GH to a substitute `gh` script
  for tests.
.EXAMPLE
  pwsh -NoProfile -File scripts/deliver.ps1 -Prepare -Title "feat(x): do y" -BodyFile pr.md
.EXAMPLE
  pwsh -NoProfile -File scripts/deliver.ps1   # reuse the branch's open PR
#>
[CmdletBinding()]
param(
    [string]$Title,
    [string]$BodyFile,
    [string]$Base = 'main',
    [int]$TimeoutMinutes = 60,
    [int]$PollSeconds = 15,
    [switch]$Prepare,
    [switch]$NoStateCheck,
    [switch]$Json
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$ghCommand = if ($env:AURORE_GH) { $env:AURORE_GH } else { 'gh' }
$log = [System.Collections.Generic.List[string]]::new()
function Write-Step([string]$Text) { $log.Add($Text); if (-not $Json) { Write-Host "deliver: $Text" } }
function Stop-Delivery([string]$Text, [int]$Code = 1) {
    $log.Add("STOP: $Text")
    if ($Json) { [ordered]@{ delivered = $false; error = $Text; steps = $log } | ConvertTo-Json -Depth 4 }
    else { Write-Host "deliver: STOP: $Text" }
    exit $Code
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
function Invoke-Git {
    $output = & git @args 2>&1
    [pscustomobject]@{ Code = $LASTEXITCODE; Text = (@($output | ForEach-Object { "$_" }) -join "`n").Trim() }
}
# Deletes the Actions caches of one ref; with -KeepNewest, all but the newest one of each job.
# Never stops a delivery: a cache left behind only costs space.
function Remove-CiCache([string]$Ref, [switch]$KeepNewest) {
    $list = Invoke-Gh api "repos/{owner}/{repo}/actions/caches?ref=$Ref&per_page=100"
    if ($list.Code -ne 0) { Write-Step "CI caches of $Ref not listed: $($list.All)"; return }
    $caches = @(($list.Text | ConvertFrom-Json).actions_caches | Where-Object { $_ -and $_.ref -ceq $Ref })
    if ($KeepNewest) {
        # ci.yml names a cache <job>-<run id>-<attempt>; another name has no older version.
        $caches = @($caches | Where-Object { $_.key -match '-\d+-\d+$' } |
            Group-Object { $_.key -replace '-\d+-\d+$', '' } |
            ForEach-Object { $_.Group | Sort-Object { [datetime]$_.created_at } -Descending | Select-Object -Skip 1 })
    }
    $bytes = 0
    $deleted = 0
    foreach ($cache in $caches) {
        $result = Invoke-Gh api "repos/{owner}/{repo}/actions/caches/$($cache.id)" --method DELETE
        if ($result.Code -ne 0) { Write-Step "CI cache $($cache.key) not deleted: $($result.All)"; continue }
        $deleted++
        $bytes += $cache.size_in_bytes
    }
    if ($deleted -gt 0) { Write-Step "deleted $deleted CI cache(s) of $Ref ($([math]::Round($bytes / 1MB)) MB)" }
}

# 1. Preconditions.
$branch = (Invoke-Git rev-parse --abbrev-ref HEAD).Text
if (-not $branch -or $branch -eq 'HEAD') { Stop-Delivery 'detached HEAD' }
if ($branch -eq $Base) { Stop-Delivery "refusing to deliver from $Base" }
$dirty = (Invoke-Git status --porcelain).Text
if ($dirty) { Stop-Delivery "working tree is not clean:`n$dirty" }
$head = (Invoke-Git rev-parse HEAD).Text
[void](Invoke-Git fetch --quiet origin $Base)
$ahead = (Invoke-Git rev-list --count "origin/$Base..HEAD").Text
if ($ahead -eq '0') { Stop-Delivery "branch $branch has no commit beyond origin/$Base" }
Write-Step "branch $branch at $head ($ahead commit(s) ahead of origin/$Base)"
if (-not $Prepare) {
    $others = Invoke-Gh pr list --state open --base $Base --json 'number,headRefName,headRefOid'
    if ($others.Code -ne 0) { Stop-Delivery "gh pr list failed: $($others.All)" }
    foreach ($other in @($others.Text | ConvertFrom-Json)) {
        if ($other.headRefName -eq $branch) { continue }
        if ((Invoke-Git merge-base --is-ancestor $other.headRefOid HEAD).Code -eq 0) {
            Stop-Delivery "this branch contains PR #$($other.number), which must merge first"
        }
    }
    # The protected branch accepts only a head that contains it: do not spend a CI run on another one.
    if ((Invoke-Git merge-base --is-ancestor "origin/$Base" HEAD).Code -ne 0) {
        Stop-Delivery "this branch does not contain origin/${Base}: run git merge origin/$Base, then deliver again"
    }
}

# 2. Offline state check.
if (-not $NoStateCheck) {
    $root = (Invoke-Git rev-parse --show-toplevel).Text
    $checker = Join-Path $root 'scripts/verify_project_state.ps1'
    $state = & pwsh -NoProfile -File $checker -CheckTracked -Json 2>&1
    if ($LASTEXITCODE -ne 0) {
        Stop-Delivery "state checker failed:`n$(@($state) -join "`n")"
    }
    $generated = & pwsh -NoProfile -File (Join-Path $root 'scripts/update_state.ps1') -Check 2>&1
    if ($LASTEXITCODE -ne 0) { Stop-Delivery "generated state is stale:`n$(@($generated) -join "`n")" }
    Write-Step 'state checker: consistent; generated state up to date'
}

# 3. Push once and find or create the PR.
$push = Invoke-Git push --quiet -u origin $branch
if ($push.Code -ne 0) { Stop-Delivery "push failed: $($push.Text)" }
Write-Step "pushed $branch"
$list = Invoke-Gh pr list --head $branch --state open --json 'number,isDraft'
if ($list.Code -ne 0) { Stop-Delivery "gh pr list failed: $($list.All)" }
$open = @($list.Text | ConvertFrom-Json)
if ($open.Count -gt 1) { Stop-Delivery "several open PRs for $branch" }
$markReady = $false
if ($open.Count -eq 1) {
    $number = [int]$open[0].number
    $markReady = (-not $Prepare) -and [bool]$open[0].isDraft
    Write-Step "reusing PR #$number"
} else {
    if (-not $Title -or -not $BodyFile) { Stop-Delivery 'no open PR: -Title and -BodyFile are required to create one' }
    if (-not (Test-Path -LiteralPath $BodyFile)) { Stop-Delivery "body file not found: $BodyFile" }
    $createArgs = @('pr', 'create', '--base', $Base, '--head', $branch, '--title', $Title, '--body-file', $BodyFile)
    if ($Prepare) { $createArgs += '--draft' }
    $create = Invoke-Gh @createArgs
    if ($create.Code -ne 0) { Stop-Delivery "gh pr create failed: $($create.All)" }
    $match = [regex]::Match($create.Text, '/pull/(\d+)')
    if (-not $match.Success) { Stop-Delivery "cannot read the PR number from: $($create.All)" }
    $number = [int]$match.Groups[1].Value
    Write-Step "created PR #$number ($(if ($Prepare) { 'draft' } else { 'Ready' }))"
}
if ($Prepare) {
    $prepared = [ordered]@{ delivered = $false; prepared = $true; pr = $number; head = $head; branch = $branch; steps = $log }
    if ($Json) { $prepared | ConvertTo-Json -Depth 4 } else { Write-Host "deliver: prepared PR #$number; record it, commit, then run deliver.ps1 again" }
    exit 0
}
# A run restores the newest cache of its job. The caches of a manual run belong to the branch: no PR run reads them.
Remove-CiCache "refs/pull/$number/merge" -KeepNewest
Remove-CiCache "refs/heads/$branch"

# 4. Observe the pushed head on the PR. For a draft, also wait until GitHub has
#    registered that push's (skipped) run: marking Ready earlier races the push's
#    synchronize event, whose run then cancels the Ready run (same concurrency group).
$deadline = (Get-Date).AddMinutes($TimeoutMinutes)
while ($true) {
    $view = Invoke-Gh pr view $number --json 'headRefOid,state'
    if ($view.Code -eq 0) {
        $pr = $view.Text | ConvertFrom-Json
        if ($pr.state -ne 'OPEN') { Stop-Delivery "PR #$number is $($pr.state)" }
        if ($pr.headRefOid -eq $head) {
            if (-not $markReady) { break }
            $registered = Invoke-Gh run list --commit $head --event pull_request --json 'databaseId'
            if ($registered.Code -eq 0 -and @($registered.Text | ConvertFrom-Json).Count -gt 0) { break }
        }
    }
    if ((Get-Date) -gt $deadline) { Stop-Delivery "PR #$number never showed head $head" }
    Start-Sleep -Seconds $PollSeconds
}
Write-Step "PR #$number head is $head"
if ($markReady) {
    $ready = Invoke-Gh pr ready $number
    if ($ready.Code -ne 0) { Stop-Delivery "gh pr ready failed: $($ready.All)" }
    Write-Step "PR #$number marked Ready"
}

# 5. Wait for this head's quality-gate. Only gates of pull_request runs count (the
#    protected context); a manual or scheduled run's gate on the same commit does
#    not satisfy the rule. Skipped gates (draft events) are ignored. A
#    cancelled run (superseded inside the PR's concurrency group) is rerun once on
#    the same head; any other failure stops.
$rerun = $false
while ($true) {
    $prRuns = Invoke-Gh api "repos/{owner}/{repo}/actions/runs?head_sha=$head&event=pull_request&per_page=100"
    $checks = Invoke-Gh api "repos/{owner}/{repo}/commits/$head/check-runs?check_name=quality-gate&per_page=100"
    if ($prRuns.Code -eq 0 -and $checks.Code -eq 0) {
        $suites = @(($prRuns.Text | ConvertFrom-Json).workflow_runs | ForEach-Object { [long]$_.check_suite_id })
        $gates = @(($checks.Text | ConvertFrom-Json).check_runs |
                   Where-Object { $_.head_sha -eq $head -and $_.conclusion -ne 'skipped' -and [long]$_.check_suite.id -in $suites } |
                   Sort-Object { [long]$_.id } -Descending)
        if ($gates.Count -gt 0 -and @($gates | Where-Object status -ne 'completed').Count -eq 0) {
            $latest = $gates[0]
            if ($latest.conclusion -eq 'success') { break }
            if ($latest.conclusion -eq 'cancelled' -and -not $rerun) {
                $cancelled = Invoke-Gh run list --commit $head --event pull_request --json 'databaseId,conclusion'
                if ($cancelled.Code -ne 0) {
                    # Which run to rerun is unknown: ask again, like the loop's other failed calls.
                    if ((Get-Date) -gt $deadline) { Stop-Delivery "gh run list failed until the deadline: $($cancelled.All)" }
                    Start-Sleep -Seconds $PollSeconds
                    continue
                }
                $target = @(($cancelled.Text | ConvertFrom-Json) | Where-Object conclusion -eq 'cancelled' | Sort-Object { [long]$_.databaseId } -Descending)
                if ($target.Count -gt 0) {
                    $again = Invoke-Gh run rerun $target[0].databaseId
                    if ($again.Code -ne 0) { Stop-Delivery "gh run rerun failed: $($again.All)" }
                    $rerun = $true
                    Write-Step "quality-gate run $($target[0].databaseId) was cancelled; rerunning it on the same head"
                    Start-Sleep -Seconds $PollSeconds
                    continue
                }
            }
            Stop-Delivery "quality-gate on $head concluded '$($latest.conclusion)': fix, commit and deliver again" 2
        }
    }
    if ((Get-Date) -gt $deadline) { Stop-Delivery "timed out waiting for quality-gate on $head" }
    Start-Sleep -Seconds $PollSeconds
}
Write-Step "quality-gate success on $head"

# 6. Exact-head merge.
$merge = Invoke-Gh pr merge $number --merge --match-head-commit $head --delete-branch
if ($merge.Code -ne 0) { Stop-Delivery "gh pr merge failed: $($merge.All)" }
$merged = Invoke-Gh pr view $number --json 'state,mergeCommit'
if ($merged.Code -ne 0) { Stop-Delivery "gh pr merge succeeded for PR #$number, but gh pr view failed: $($merged.All)" }
$final = $merged.Text | ConvertFrom-Json
if ($final.state -ne 'MERGED') { Stop-Delivery "PR #$number is $($final.state) after merge" }
$mergeCommit = $final.mergeCommit.oid
Write-Step "PR #$number MERGED at $mergeCommit"
Remove-CiCache "refs/pull/$number/merge"
Remove-CiCache "refs/heads/$branch"

# 7. Cleanup: remote branch gone, main fast-forwarded, local branch deleted.
if ((Invoke-Git ls-remote --heads origin $branch).Text) {
    $del = Invoke-Git push --quiet origin --delete $branch
    if ($del.Code -ne 0) { Stop-Delivery "remote branch $branch still exists: $($del.Text)" }
}
$current = (Invoke-Git rev-parse --abbrev-ref HEAD).Text
# `gh pr merge --delete-branch` may already have switched to the base.
$movedOn = $current -notin $branch, $Base
if ($movedOn) {
    # The next task is under way here: update the base without touching the checkout.
    $pull = Invoke-Git fetch --quiet origin "${Base}:$Base"
} else {
    if ($current -ne $Base) {
        $switch = Invoke-Git switch --quiet $Base
        if ($switch.Code -ne 0) { Stop-Delivery "cannot switch to ${Base}: $($switch.Text)" }
    }
    $pull = Invoke-Git pull --quiet --ff-only origin $Base
}
if ($pull.Code -ne 0) { Stop-Delivery "fast-forward of $Base failed: $($pull.Text)" }
if ((Invoke-Git branch --list $branch).Text) {
    $local = Invoke-Git branch -d $branch
    if ($local.Code -ne 0) { Stop-Delivery "local branch $branch not deleted: $($local.Text)" }
}
$parent = (Invoke-Git rev-parse "$mergeCommit^2").Text
if ($parent -ne $head) { Stop-Delivery "merge second parent $parent differs from the reviewed head $head" }
Write-Step "cleaned up: $Base at $((Invoke-Git rev-parse $Base).Text), $branch deleted"
if ($movedOn) { Write-Step "still on ${current}: run git merge origin/$Base there before its delivery" }

$result = [ordered]@{ delivered = $true; pr = $number; reviewedHead = $head; mergeCommit = $mergeCommit; branch = $branch; steps = $log }
if ($Json) { $result | ConvertTo-Json -Depth 4 } else { Write-Host "deliver: delivered PR #$number" }
