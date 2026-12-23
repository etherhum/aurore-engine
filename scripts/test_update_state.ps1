#Requires -Version 7.2
[CmdletBinding()]
param()

# Fixture tests for scripts/update_state.ps1 (ADR-0039 Decision 3). Each case builds
# a small repository tree (MILESTONES, FEATURES, PROJECT_STATUS, two ledgers) in a
# temporary folder; no Git, network or real ledger is touched.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$generator = Join-Path $PSScriptRoot 'update_state.ps1'
$root = Join-Path ([System.IO.Path]::GetTempPath()) ('aurore-update-state-' + [guid]::NewGuid().ToString('N'))
$failures = [System.Collections.Generic.List[string]]::new()
$passed = 0

function Write-File([string]$Path, [string]$Text) {
    [void][System.IO.Directory]::CreateDirectory((Split-Path -Parent $Path))
    [System.IO.File]::WriteAllText($Path, $Text)
}

function New-Tree([string]$Name, [string]$ActiveMarks, [string]$ActiveState, [string]$Task, [string]$Phase, [switch]$Planned) {
    $dir = Join-Path $root $Name
    Write-File (Join-Path $dir 'MILESTONES.md') @"
# Milestones
## Execution index
| Work item | Phase | Feature | State | Depends on |
|---|---|---|---|---|
| M1 | 1 | 9001-done | COMPLETE | none |
| M2 | 2 | 9002-active | $ActiveState | M1 |
$(if ($Planned) { '| M3 | 3 | 9003-planned | PLANNED | M2 |' })
## Later
"@
    if ($Planned) {
        Write-File (Join-Path $dir '.specify/specs/9003-planned/tasks.md') "# Tasks`nMilestone: M3`nFeature-ID: F9003`nStatus: APPROVED`n- [ ] T000 — Start the next.`n"
    }
    Write-File (Join-Path $dir 'FEATURES.md') "# Features`n- [x] F9001 — Done.`n- [ ] F9002 — Active.`n"
    Write-File (Join-Path $dir '.specify/specs/9001-done/tasks.md') "# Tasks`nFeature-ID: F9001`nStatus: COMPLETE`n- [x] T000 — First.`n"
    $marks = $ActiveMarks.ToCharArray()
    Write-File (Join-Path $dir '.specify/specs/9002-active/tasks.md') ("# Tasks`nMilestone: M2`nFeature-ID: F9002`nStatus: IN_PROGRESS`n" +
        "- [$($marks[0])] T000 — Decide the thing.`n- [$($marks[1])] T001 — Build the thing.`n- [$($marks[2])] T002 — Prove the thing.`n")
    Write-File (Join-Path $dir 'PROJECT_STATUS.md') @"
# Status

Last updated: 2026-01-01

## Execution checkpoint

- Milestone: M2
- Feature: 9002-active
- Task: $Task
- Phase: $Phase
- Branch: feature/9002-thing
- Integration base: abc1234
- Checkpoint: HEAD
- Blocked by: none
- Resume: old text

## Next allowed action

**Only allowed action:** old text
"@
    $dir
}

function Invoke-Generator([string]$Dir, [string[]]$Extra) {
    $out = & pwsh -NoProfile -File $generator -Root $Dir -Today 2026-02-02 -Json @Extra 2>&1
    $code = $LASTEXITCODE
    $text = @($out) -join "`n"
    $result = try { $text | ConvertFrom-Json } catch { $null }
    if ($null -eq $result) { throw "exit $code, output is not JSON:`n$text" }
    [pscustomobject]@{ Code = $code; Result = $result }
}
function Read-File([string]$Dir, [string]$Relative) { [System.IO.File]::ReadAllText((Join-Path $Dir $Relative)) }
function Assert-Case([string]$Name, [scriptblock]$Body) {
    try { & $Body; $script:passed++ } catch { $failures.Add("${Name}: $($_.Exception.Message)") }
}

try {
    Assert-Case 'host selection, publication pin, replay and return to a skipped task' {
        $d = New-Tree 'host' 'xx ' 'IN_PROGRESS' '9002:T002' 'publication'
        $path = Join-Path $d '.specify/specs/9002-active/tasks.md'
        $ledger = @'
Feature-ID: F9002
- [x] T001 — Selection.
  Host: windows
  Depends on: none
- [x] T002 — Inventory.
  Host: windows
  Depends on: T001
- [ ] T003 — Probe.
  Host: mac
  Depends on: T001
- [ ] T008 — Events.
  Host: windows
  Depends on: T002
- [ ] T018 — Converge.
  Host: any
  Depends on: T003, T008
'@
        Write-File $path $ledger
        [void](Invoke-Generator $d @('-ExecutionHost','windows'))
        $before = Read-File $d 'PROJECT_STATUS.md'
        $pin = (Invoke-Generator $d @('-Preview','-ExecutionHost','mac')).Result
        if ($pin.Id -ne '9002:T002' -or $pin.Reason -notmatch 'publication') { throw 'publication lost' }
        foreach ($os in 'windows','mac') {
            $preview = (Invoke-Generator $d @('-Preview','-AfterMerge','-ExecutionHost',$os)).Result
            $want = if ($os -eq 'windows') { '9002:T008' } else { '9002:T003' }
            if ($preview.Id -ne $want -or $preview.Required -ne $os -or $preview.Reason) { throw "bad $os preview" }
        }
        if ($before -cne (Read-File $d 'PROJECT_STATUS.md')) { throw 'preview changed status' }
        Write-File $path ($ledger.Replace('[ ] T008','[~] T008'))
        [void](Invoke-Generator $d @('-AfterMerge','-Phase','implementation','-Task','9002:T008','-Branch','feature/events','-Base','abc1234','-ExecutionHost','windows'))
        if ((Invoke-Generator $d @('-Check')).Code -ne 0) { throw 'recorded host did not replay' }
        $pin = (Invoke-Generator $d @('-Preview','-ExecutionHost','mac')).Result
        if ($pin.Id -ne '9002:T008' -or $pin.Reason -notmatch 'implementation') { throw 'active work lost' }
        Write-File $path ($ledger.Replace('[ ] T008','[x] T008'))
        [void](Invoke-Generator $d @('-Phase','publication'))
        $wait = (Invoke-Generator $d @('-Preview','-AfterMerge','-ExecutionHost','windows')).Result
        if ($wait.Reason -notmatch 'T003.*mac') { throw 'premature convergence or missing host' }
        $next = (Invoke-Generator $d @('-Preview','-AfterMerge','-ExecutionHost','mac')).Result
        if ($next.Id -ne '9002:T003') { throw 'skipped row lost' }
    }
    Assert-Case 'generated tree is stable and keeps its date' {
        $d = New-Tree 'stable' 'x~ ' 'IN_PROGRESS' '9002:T001' 'implementation'
        [void](Invoke-Generator $d @())
        $before = Read-File $d 'PROJECT_STATUS.md'
        $r = Invoke-Generator $d @('-Check')
        if ($r.Code -ne 0 -or @($r.Result.changed).Count -ne 0) { throw "check not clean: $($r.Result.changed)" }
        [void](Invoke-Generator $d @())
        if ((Read-File $d 'PROJECT_STATUS.md') -cne $before) { throw 'a second run changed the file' }
        if ($before -notmatch 'continue 9002:T001 \(Build the thing\) on branch `feature/9002-thing`') { throw "unexpected resume: $before" }
    }
    Assert-Case 'a finished ledger completes its index row and feature' {
        $d = New-Tree 'finished' 'xxx' 'IN_PROGRESS' '9002:T002' 'publication'
        $r = Invoke-Generator $d @('-Check')
        if ($r.Code -ne 1) { throw 'check did not report stale state' }
        [void](Invoke-Generator $d @())
        if ((Read-File $d 'MILESTONES.md') -notmatch '\| M2 \| 2 \| 9002-active \| COMPLETE \| M1 \|') { throw 'row not COMPLETE' }
        if ((Read-File $d 'FEATURES.md') -notmatch '- \[x\] F9002') { throw 'feature not checked' }
        $status = Read-File $d 'PROJECT_STATUS.md'
        if ($status -notmatch '- Task: 9002:T002' -or $status -notmatch '- Phase: publication') { throw 'publication checkpoint lost' }
        if ($status -notmatch 'Last updated: 2026-02-02') { throw 'date not refreshed' }
        if ($status -notmatch 'deliver 9002:T002''s open PR') { throw "unexpected resume: $status" }
    }
    Assert-Case 'a falsely complete row is reopened' {
        $d = New-Tree 'reopen' 'x  ' 'COMPLETE' '9002:T001' 'selection'
        [void](Invoke-Generator $d @())
        if ((Read-File $d 'MILESTONES.md') -notmatch '\| M2 \| 2 \| 9002-active \| IN_PROGRESS \|') { throw 'row not reopened' }
        if ((Read-File $d 'FEATURES.md') -notmatch '- \[ \] F9002') { throw 'feature wrongly checked' }
    }
    Assert-Case 'a delivered task moves the checkpoint to the next open task' {
        $d = New-Tree 'advance' 'xx ' 'IN_PROGRESS' '9002:T001' 'implementation'
        [void](Invoke-Generator $d @())
        $status = Read-File $d 'PROJECT_STATUS.md'
        if ($status -notmatch '- Task: 9002:T002' -or $status -notmatch '- Phase: selection') { throw "did not advance: $status" }
        if ($status -notmatch '\*\*Only allowed action:\*\* `/next` — start 9002:T002 \(Prove the thing\)\.') { throw 'next action not generated' }
    }
    Assert-Case 'publication keeps the just-completed task' {
        $d = New-Tree 'publish' 'xx ' 'IN_PROGRESS' '9002:T001' 'implementation'
        [void](Invoke-Generator $d @('-Phase', 'publication'))
        $status = Read-File $d 'PROJECT_STATUS.md'
        if ($status -notmatch '- Task: 9002:T001' -or $status -notmatch '- Phase: publication') { throw "moved off the delivered task: $status" }
        if ($status -notmatch 'once it is MERGED, 9002:T002 \(Prove the thing\)') { throw 'successor not named' }
    }
    Assert-Case 'the last task in publication keeps its milestone and names the planned one' {
        $d = New-Tree 'last' 'xxx' 'IN_PROGRESS' '9002:T002' 'implementation' -Planned
        [void](Invoke-Generator $d @('-Phase', 'publication'))
        $status = Read-File $d 'PROJECT_STATUS.md'; $index = Read-File $d 'MILESTONES.md'
        if ($status -notmatch '- Milestone: M2' -or $status -notmatch '- Task: 9002:T002') { throw "left the delivering milestone: $status" }
        if ($index -notmatch '\| M2 \| 2 \| 9002-active \| COMPLETE \|' -or $index -notmatch '\| M3 \| 3 \| 9003-planned \| PLANNED \|') { throw "index wrong: $index" }
        if ($status -notmatch 'once it is MERGED, M3 opens with 9003:T000 \(Start the next\)') { throw "successor not named: $status" }
    }
    Assert-Case 'a completed milestone opens the next planned one' {
        $d = New-Tree 'open' 'xxx' 'COMPLETE' '9002:T002' 'publication' -Planned
        [void](Invoke-Generator $d @('-Phase', 'selection'))
        $status = Read-File $d 'PROJECT_STATUS.md'; $index = Read-File $d 'MILESTONES.md'
        if ($index -notmatch '\| M3 \| 3 \| 9003-planned \| IN_PROGRESS \|') { throw "planned row not opened: $index" }
        if ($status -notmatch '- Milestone: M3' -or $status -notmatch '- Feature: 9003-planned' -or $status -notmatch '- Task: 9003:T000') { throw "checkpoint not moved: $status" }
    }
    Assert-Case 'explicit overrides set the checkpoint' {
        $d = New-Tree 'override' 'x  ' 'IN_PROGRESS' '9002:T001' 'selection'
        [void](Invoke-Generator $d @('-Task', '9002:T001', '-Phase', 'implementation', '-Branch', 'feature/9002-build', '-Base', 'def5678'))
        $status = Read-File $d 'PROJECT_STATUS.md'
        foreach ($want in @('- Phase: implementation', '- Branch: feature/9002-build', '- Integration base: def5678')) {
            if ($status -notmatch [regex]::Escape($want)) { throw "missing '$want'" }
        }
    }
    Assert-Case 'a blocked checkpoint keeps its hand-written resume' {
        $d = New-Tree 'blocked' 'x  ' 'IN_PROGRESS' '9002:T001' 'blocked'
        $path = Join-Path $d 'PROJECT_STATUS.md'
        [System.IO.File]::WriteAllText($path, (Read-File $d 'PROJECT_STATUS.md').Replace('- Blocked by: none', '- Blocked by: waiting for the human'))
        [void](Invoke-Generator $d @())
        if ((Read-File $d 'PROJECT_STATUS.md') -notmatch '- Resume: old text') { throw 'blocked resume overwritten' }
    }
}
finally {
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}

Write-Output "Update-state fixtures: $passed passed, $($failures.Count) failed"
foreach ($failure in $failures) { Write-Output "FAIL $failure" }
if ($failures.Count -ne 0) { exit 1 }
