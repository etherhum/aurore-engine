#Requires -Version 7.2
[CmdletBinding()]
param()

# Fixture tests for scripts/deliver.ps1: a temporary bare "origin", a clone with a
# task branch, and a fake `gh` (AURORE_GH) that keeps PR state in a JSON file and
# performs the merge in the bare repository. No network or real GitHub access.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$deliver = Join-Path $PSScriptRoot 'deliver.ps1'
$root = Join-Path ([System.IO.Path]::GetTempPath()) ('aurore-deliver-' + [guid]::NewGuid().ToString('N'))
$failures = [System.Collections.Generic.List[string]]::new()
$passed = 0

$fakeGh = @'
$ErrorActionPreference = 'Stop'
$statePath = $env:AURORE_FAKE_STATE
$origin = $env:AURORE_FAKE_ORIGIN
$s = Get-Content -Raw $statePath | ConvertFrom-Json -AsHashtable
$s.calls += ,($args -join ' ')
# The real gh writes its notices and errors to stderr.
if ($s.notice) { [Console]::Error.WriteLine('A new release of gh is available') }
function Save { $s | ConvertTo-Json -Depth 6 | Set-Content -NoNewline $statePath }
function OriginHead([string]$b) { (git --git-dir $origin rev-parse "refs/heads/$b" 2>$null) }
$cmd = "$($args[0]) $($args[1])"
switch -Regex ($cmd) {
  '^pr list' {
    if ($args -contains '--base') { Save; ConvertTo-Json -InputObject @($s.others | Where-Object { $_ }); break }
    if ($s.pr -and $s.pr.state -eq 'OPEN') { Save; '[{"number":' + $s.pr.number + ',"isDraft":' + ($s.pr.isDraft.ToString().ToLower()) + '}]' } else { Save; '[]' }
  }
  '^pr create' { $s.pr = @{ number = 7; isDraft = ($args -contains '--draft'); state = 'OPEN'; branch = $s.branch; mergeCommit = $null }; Save; 'https://github.com/o/r/pull/7' }
  '^pr view' {
    if ($s.finalViewFails -and $s.pr.state -eq 'MERGED') { Save; [Console]::Error.WriteLine('HTTP 502: Bad Gateway'); exit 1 }
    $fields = $args[$args.IndexOf('--json') + 1]
    if ($fields -like '*headRefOid*') { Save; (@{ headRefOid = (OriginHead $s.pr.branch); state = $s.pr.state } | ConvertTo-Json) }
    else { Save; (@{ state = $s.pr.state; mergeCommit = @{ oid = $s.pr.mergeCommit } } | ConvertTo-Json) }
  }
  '^api repos/\{owner\}/\{repo\}/actions/caches' {
    if ($s.cacheApiFails) { Save; [Console]::Error.WriteLine('HTTP 403: Forbidden'); exit 1 }
    if ($args -contains 'DELETE') { $id = [int]($args[1] -split '/')[-1]; $s.caches = @($s.caches | Where-Object { $_.id -ne $id }); Save; break }
    # Every ref is returned, whatever was asked: the script must not trust the filter.
    Save; (@{ actions_caches = @($s.caches) } | ConvertTo-Json -Depth 4); break
  }
  '^api repos/\{owner\}/\{repo\}/actions' {
    Save; (@{ workflow_runs = @(@{ id = 41; check_suite_id = 100 }, @{ id = 40; check_suite_id = 90 }) } | ConvertTo-Json -Depth 4); break
  }
  '^api repos' {
    $sha = ([regex]::Match($args[1], 'commits/([0-9a-f]+)/')).Groups[1].Value
    $gate = $s.gate
    if ($gate -eq 'cancelled-then-success') { $gate = if ($s.calls | Where-Object { $_ -like 'run rerun*' }) { 'success' } else { 'cancelled' } }
    # Suite 90 is the draft push's skipped run, 100 the Ready run, 500 a manual
    # (workflow_dispatch) run whose gate must not count for the PR.
    $runs = @(@{ id = 9; head_sha = $sha; status = 'completed'; conclusion = 'skipped'; check_suite = @{ id = 90 } },
              @{ id = 50; head_sha = $sha; status = 'completed'; conclusion = 'success'; check_suite = @{ id = 500 } })
    if ($gate -ne 'none') { $runs += @{ id = 2; head_sha = $sha; status = 'completed'; conclusion = $gate; check_suite = @{ id = 100 } } }
    Save; (@{ check_runs = $runs } | ConvertTo-Json -Depth 4)
  }
  '^run list' {
    if ($s.runListFails) { $s.runListFails = $false; Save; [Console]::Error.WriteLine('HTTP 502: Bad Gateway'); exit 1 }
    if ($s.pr -and $s.pr.isDraft -and -not ($s.calls | Where-Object { $_ -like 'run list*' } | Select-Object -Skip 1)) { Save; '[]' }
    else { Save; '[{"databaseId":41,"conclusion":"cancelled"}]' }
  }
  '^run rerun' { Save }
  '^pr ready' {
    if (-not ($s.calls | Where-Object { $_ -like 'run list*' })) { Save; 'marked Ready before the push run was registered'; exit 4 }
    $s.pr.isDraft = $false; Save
  }
  '^pr merge' {
    $want = $args[$args.IndexOf('--match-head-commit') + 1]
    if ($s.lateCommit) {
      # Somebody pushes to the PR after its gate passed.
      $late = Join-Path (Split-Path $origin) 'late'
      git clone --quiet --branch $s.pr.branch $origin $late 2>&1 | Out-Null
      git -C $late -c user.name=t -c user.email=t@t commit --quiet --allow-empty -m 'late'
      git -C $late push --quiet origin $s.pr.branch 2>&1 | Out-Null
    }
    if ((OriginHead $s.pr.branch) -ne $want) { Save; [Console]::Error.WriteLine('head mismatch'); exit 1 }
    $work = Join-Path (Split-Path $origin) ('merge-' + [guid]::NewGuid().ToString('N'))
    git clone --quiet $origin $work 2>&1 | Out-Null
    git -C $work -c user.name=t -c user.email=t@t merge --quiet --no-ff "origin/$($s.pr.branch)" -m "Merge PR" 2>&1 | Out-Null
    git -C $work push --quiet origin main 2>&1 | Out-Null
    git -C $work push --quiet origin --delete $s.pr.branch 2>&1 | Out-Null
    $s.pr.mergeCommit = (git -C $work rev-parse HEAD); $s.pr.state = 'MERGED'; Save
    # The next task started here while the delivery waited.
    if ($s.moveOn) { git switch --quiet -c feature/9999-next; Set-Content wip.txt 'work' }
  }
  default { Save; "unexpected gh call: $($args -join ' ')"; exit 3 }
}
'@

function New-Fixture([string]$Name, [string]$Gate, [hashtable]$Pr) {
    $dir = Join-Path $root $Name
    $origin = Join-Path $dir 'origin.git'
    $clone = Join-Path $dir 'clone'
    [void](New-Item -ItemType Directory -Force $dir)
    git init --quiet --bare --initial-branch=main $origin 2>&1 | Out-Null
    git clone --quiet $origin $clone 2>&1 | Out-Null
    git -C $clone switch --quiet -c main 2>&1 | Out-Null
    Set-Content (Join-Path $clone 'a.txt') 'one'
    git -C $clone add a.txt; git -C $clone -c user.name=t -c user.email=t@t commit --quiet -m init
    git -C $clone push --quiet -u origin main 2>&1 | Out-Null
    git -C $clone switch --quiet -c feature/9999-task
    Set-Content (Join-Path $clone 'a.txt') 'two'
    git -C $clone add a.txt; git -C $clone -c user.name=t -c user.email=t@t commit --quiet -m 'feat: task'
    if ($Pr) {
        git -C $clone push --quiet -u origin feature/9999-task 2>&1 | Out-Null
        $Pr.branch = 'feature/9999-task'; $Pr.state = 'OPEN'; $Pr.mergeCommit = $null
    }
    $state = Join-Path $dir 'state.json'
    (@{ gate = $Gate; branch = 'feature/9999-task'; pr = $Pr; calls = @(); others = @(); moveOn = $false; lateCommit = $false; notice = $false; runListFails = $false; finalViewFails = $false; caches = @(); cacheApiFails = $false } | ConvertTo-Json -Depth 6) | Set-Content -NoNewline $state
    $gh = Join-Path $dir 'gh.ps1'
    Set-Content $gh $fakeGh
    Set-Content (Join-Path $dir 'body.md') 'body'
    [pscustomobject]@{ Dir = $dir; Origin = $origin; Clone = $clone; State = $state; Gh = $gh; Body = (Join-Path $dir 'body.md') }
}

function Invoke-Deliver($Fixture, [string[]]$Extra, [int]$Timeout = 1) {
    $env:AURORE_GH = $Fixture.Gh; $env:AURORE_FAKE_STATE = $Fixture.State; $env:AURORE_FAKE_ORIGIN = $Fixture.Origin
    Push-Location $Fixture.Clone
    try {
        $out = & pwsh -NoProfile -File $deliver -NoStateCheck -PollSeconds 0 -TimeoutMinutes $Timeout -Json @Extra 2>&1
        [pscustomobject]@{ Code = $LASTEXITCODE; Text = (@($out) -join "`n") }
    } finally { Pop-Location }
}

function Edit-State($Fixture, [hashtable]$Values) {
    $state = Get-Content -Raw $Fixture.State | ConvertFrom-Json -AsHashtable
    foreach ($key in $Values.Keys) { $state[$key] = $Values[$key] }
    $state | ConvertTo-Json -Depth 6 | Set-Content -NoNewline $Fixture.State
}

function Assert-Case([string]$Name, [scriptblock]$Check) {
    try { & $Check; $script:passed++ } catch { $failures.Add("${Name}: $($_.Exception.Message)") }
}

try {
    Assert-Case 'happy path creates, waits and merges' {
        $f = New-Fixture 'happy' 'success' $null
        $head = git -C $f.Clone rev-parse HEAD
        $r = Invoke-Deliver $f @('-Title', 'feat: task', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        $result = $r.Text | ConvertFrom-Json
        if (-not $result.delivered -or $result.reviewedHead -ne $head) { throw "bad result: $($r.Text)" }
        if (git --git-dir $f.Origin branch --list 'feature/9999-task') { throw 'remote branch survived' }
        if (git -C $f.Clone branch --list 'feature/9999-task') { throw 'local branch survived' }
        if ((git -C $f.Clone rev-parse --abbrev-ref HEAD) -ne 'main') { throw 'not back on main' }
        if ((git -C $f.Clone rev-parse 'HEAD^2') -ne $head) { throw 'main is not the merge of the reviewed head' }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if (-not ($calls | Where-Object { $_ -like "pr merge 7 --merge --match-head-commit $head --delete-branch" })) { throw 'no exact-head merge call' }
    }
    Assert-Case 'reuses an open draft PR and marks it Ready' {
        $f = New-Fixture 'draft' 'success' @{ number = 7; isDraft = $true }
        $r = Invoke-Deliver $f @()
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if (-not ($calls -contains 'pr ready 7')) { throw 'draft was not marked Ready' }
        if ($calls | Where-Object { $_ -like 'pr create*' }) { throw 'created a second PR' }
    }
    Assert-Case 'prepare creates a draft, then delivery readies and merges the new head' {
        $f = New-Fixture 'prepare' 'success' $null
        $r = Invoke-Deliver $f @('-Prepare', '-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "prepare exit $($r.Code): $($r.Text)" }
        $prep = $r.Text | ConvertFrom-Json
        if (-not $prep.prepared -or $prep.pr -ne 7) { throw "bad prepare result: $($r.Text)" }
        if (-not (Get-Content -Raw $f.State | ConvertFrom-Json).pr.isDraft) { throw 'prepared PR is not a draft' }
        Set-Content (Join-Path $f.Clone 'a.txt') 'three'
        git -C $f.Clone add a.txt; git -C $f.Clone -c user.name=t -c user.email=t@t commit --quiet -m 'docs: record PR'
        $head = git -C $f.Clone rev-parse HEAD
        $r = Invoke-Deliver $f @()
        if ($r.Code -ne 0) { throw "deliver exit $($r.Code): $($r.Text)" }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if (-not ($calls -contains 'pr ready 7')) { throw 'draft was not marked Ready' }
        if (-not ($calls | Where-Object { $_ -like "pr merge 7 --merge --match-head-commit $head --delete-branch" })) { throw 'did not merge the recorded head' }
    }
    Assert-Case 'failed quality-gate stops with exit 2 and no merge' {
        $f = New-Fixture 'failed' 'failure' $null
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 2) { throw "expected exit 2, got $($r.Code): $($r.Text)" }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if ($calls | Where-Object { $_ -like 'pr merge*' }) { throw 'merged despite a failed gate' }
        if (-not (git --git-dir $f.Origin branch --list 'feature/9999-task')) { throw 'remote branch was deleted' }
    }
    Assert-Case 'a manual run''s gate does not stand in for the PR''s' {
        $f = New-Fixture 'dispatch-only' 'none' $null
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body) -Timeout 0
        if ($r.Code -eq 0) { throw "delivered on a workflow_dispatch gate: $($r.Text)" }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if ($calls | Where-Object { $_ -like 'pr merge*' }) { throw 'merged without the PR gate' }
    }
    Assert-Case 'a cancelled gate is rerun once on the same head' {
        $f = New-Fixture 'cancelled' 'cancelled-then-success' $null
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if (@($calls | Where-Object { $_ -eq 'run rerun 41' }).Count -ne 1) { throw 'cancelled run was not rerun exactly once' }
    }
    Assert-Case 'a gate cancelled twice stops' {
        $f = New-Fixture 'cancelled2' 'cancelled' $null
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 2) { throw "expected exit 2, got $($r.Code): $($r.Text)" }
    }
    Assert-Case 'a failed run list for a cancelled gate is asked again' {
        $f = New-Fixture 'run-list-fails' 'cancelled-then-success' $null
        Edit-State $f @{ runListFails = $true }
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        $calls = (Get-Content -Raw $f.State | ConvertFrom-Json).calls
        if (@($calls | Where-Object { $_ -like 'run list*' }).Count -ne 2) { throw 'run list was not asked exactly twice' }
        if (@($calls | Where-Object { $_ -eq 'run rerun 41' }).Count -ne 1) { throw 'cancelled run was not rerun exactly once' }
    }
    Assert-Case 'stderr of successful gh calls is not parsed' {
        # Prepare, draft, cancelled gate, rerun and merge: every gh call of the script.
        $f = New-Fixture 'notice' 'cancelled-then-success' $null
        Edit-State $f @{ notice = $true }
        $r = Invoke-Deliver $f @('-Prepare', '-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "prepare exit $($r.Code): $($r.Text)" }
        $r = Invoke-Deliver $f @()
        if ($r.Code -ne 0) { throw "deliver exit $($r.Code): $($r.Text)" }
        if (-not ($r.Text | ConvertFrom-Json).delivered) { throw "bad result: $($r.Text)" }
    }
    Assert-Case 'a failed read after the merge stops with its stderr' {
        $f = New-Fixture 'final-view' 'success' $null
        Edit-State $f @{ finalViewFails = $true }
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 1 -or $r.Text -notmatch 'gh pr merge succeeded for PR #7, but gh pr view failed: HTTP 502') { throw "unexpected: $($r.Code) $($r.Text)" }
    }
    $caches = @(
        @{ id = 1; ref = 'refs/heads/main'; key = 'build-msvc-debug-10-1'; created_at = '2026-01-01T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 2; ref = 'refs/heads/main'; key = 'build-msvc-debug-11-1'; created_at = '2026-01-02T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 3; ref = 'refs/pull/7/merge'; key = 'build-msvc-debug-12-2'; created_at = '2026-01-04T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 4; ref = 'refs/pull/7/merge'; key = 'build-msvc-debug-12-1'; created_at = '2026-01-03T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 5; ref = 'refs/pull/7/merge'; key = 'tidy-1-12-1'; created_at = '2026-01-03T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 6; ref = 'refs/pull/7/merge'; key = 'tidy-2-12-1'; created_at = '2026-01-04T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 7; ref = 'refs/pull/7/merge'; key = "lfs-$('a' * 64)"; created_at = '2026-01-03T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 8; ref = 'refs/pull/70/merge'; key = 'build-msvc-debug-9-1'; created_at = '2026-01-01T00:00:00Z'; size_in_bytes = 1MB },
        @{ id = 9; ref = 'refs/heads/feature/9999-task'; key = 'build-msvc-debug-13-1'; created_at = '2026-01-04T00:00:00Z'; size_in_bytes = 1MB })
    Assert-Case 'a merge deletes the caches of its PR and branch, and no other' {
        $f = New-Fixture 'caches-merged' 'success' @{ number = 7; isDraft = $true }
        Edit-State $f @{ caches = $caches }
        $r = Invoke-Deliver $f @()
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        $left = @((Get-Content -Raw $f.State | ConvertFrom-Json).caches.id) -join ','
        if ($left -ne '1,2,8') { throw "caches left: $left" }
    }
    Assert-Case 'a PR that does not merge keeps the newest cache of each job' {
        $f = New-Fixture 'caches-open' 'failure' @{ number = 7; isDraft = $true }
        Edit-State $f @{ caches = $caches }
        $r = Invoke-Deliver $f @()
        if ($r.Code -ne 2) { throw "expected exit 2, got $($r.Code): $($r.Text)" }
        $left = @((Get-Content -Raw $f.State | ConvertFrom-Json).caches.id) -join ','
        if ($left -ne '1,2,3,5,6,7,8') { throw "caches left: $left" }
    }
    Assert-Case 'a cache that cannot be deleted does not stop the delivery' {
        $f = New-Fixture 'caches-fail' 'success' @{ number = 7; isDraft = $true }
        Edit-State $f @{ caches = $caches; cacheApiFails = $true }
        $r = Invoke-Deliver $f @()
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        if ($r.Text -notmatch 'not listed: HTTP 403') { throw "the failure was not reported: $($r.Text)" }
    }
    Assert-Case 'refuses to deliver from main' {
        $f = New-Fixture 'onmain' 'success' $null
        git -C $f.Clone switch --quiet main
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -eq 0 -or $r.Text -notmatch 'refusing to deliver from main') { throw "unexpected: $($r.Code) $($r.Text)" }
    }
    Assert-Case 'refuses a dirty working tree' {
        $f = New-Fixture 'dirty' 'success' $null
        Set-Content (Join-Path $f.Clone 'b.txt') 'untracked'
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -eq 0 -or $r.Text -notmatch 'not clean') { throw "unexpected: $($r.Code) $($r.Text)" }
        if (git --git-dir $f.Origin branch --list 'feature/9999-task') { throw 'pushed despite a dirty tree' }
    }
    Assert-Case 'a commit pushed after the gate passed is not merged' {
        $f = New-Fixture 'late-commit' 'success' $null
        Edit-State $f @{ lateCommit = $true }
        $head = git -C $f.Clone rev-parse HEAD
        $main = git --git-dir $f.Origin rev-parse main
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -eq 0 -or $r.Text -notmatch 'gh pr merge failed: head mismatch') { throw "unexpected: $($r.Code) $($r.Text)" }
        if ((git --git-dir $f.Origin rev-parse main) -ne $main) { throw 'main changed' }
        if ((git --git-dir $f.Origin rev-parse 'feature/9999-task~1') -ne $head) { throw 'the late commit was lost' }
    }
    Assert-Case 'a next task started during the wait keeps its branch and changes' {
        $f = New-Fixture 'moved-on' 'success' $null
        Edit-State $f @{ moveOn = $true }
        $head = git -C $f.Clone rev-parse HEAD
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
        if ((git -C $f.Clone rev-parse --abbrev-ref HEAD) -ne 'feature/9999-next') { throw 'left the next task' }
        if (-not (Test-Path (Join-Path $f.Clone 'wip.txt'))) { throw 'lost uncommitted work' }
        if ((git -C $f.Clone rev-parse 'main^2') -ne $head) { throw 'main was not updated' }
        if (git -C $f.Clone branch --list 'feature/9999-task') { throw 'local branch survived' }
    }
    Assert-Case 'refuses a branch that contains another open PR, but prepares it' {
        $f = New-Fixture 'stacked' 'success' $null
        Edit-State $f @{ others = @(@{ number = 6; headRefName = 'feature/9999-earlier'; headRefOid = (git -C $f.Clone rev-parse HEAD) }) }
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -eq 0 -or $r.Text -notmatch 'contains PR #6, which must merge first') { throw "unexpected: $($r.Code) $($r.Text)" }
        if (git --git-dir $f.Origin branch --list 'feature/9999-task') { throw 'pushed before the earlier PR merged' }
        $r = Invoke-Deliver $f @('-Prepare', '-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "prepare exit $($r.Code): $($r.Text)" }
    }
    Assert-Case 'another open PR that this branch does not contain changes nothing' {
        $f = New-Fixture 'unrelated' 'success' $null
        Edit-State $f @{ others = @(@{ number = 6; headRefName = 'x'; headRefOid = ('c' * 40) }) }
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -ne 0) { throw "exit $($r.Code): $($r.Text)" }
    }
    Assert-Case 'refuses a branch without the current main' {
        $f = New-Fixture 'behind' 'success' $null
        git -C $f.Clone switch --quiet main
        Set-Content (Join-Path $f.Clone 'c.txt') 'main moved'
        git -C $f.Clone add c.txt; git -C $f.Clone -c user.name=t -c user.email=t@t commit --quiet -m 'other'
        git -C $f.Clone push --quiet origin main 2>&1 | Out-Null
        git -C $f.Clone switch --quiet feature/9999-task
        $r = Invoke-Deliver $f @('-Title', 't', '-BodyFile', $f.Body)
        if ($r.Code -eq 0 -or $r.Text -notmatch 'run git merge origin/main') { throw "unexpected: $($r.Code) $($r.Text)" }
    }
    Assert-Case 'requires a title and body to create a PR' {
        $f = New-Fixture 'nobody' 'success' $null
        $r = Invoke-Deliver $f @()
        if ($r.Code -eq 0 -or $r.Text -notmatch 'Title and -BodyFile are required') { throw "unexpected: $($r.Code) $($r.Text)" }
    }
}
finally {
    Remove-Item Env:AURORE_GH, Env:AURORE_FAKE_STATE, Env:AURORE_FAKE_ORIGIN -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}

Write-Output "Delivery fixtures: $passed passed, $($failures.Count) failed"
foreach ($failure in $failures) { Write-Output "FAIL $failure" }
if ($failures.Count -ne 0) { exit 1 }
