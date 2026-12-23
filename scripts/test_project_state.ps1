#Requires -Version 7.2
[CmdletBinding()]
param()

# Fixture-local contract tests: run the real checker in fresh native pwsh processes.
# No Pester, Git repository, network, or mutable repository ledger is required.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$checker = Join-Path $PSScriptRoot 'verify_project_state.ps1'
$pwsh = Join-Path $PSHOME $(if ($IsWindows) { 'pwsh.exe' } else { 'pwsh' })
$fixtureRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('aurore-state-' + [guid]::NewGuid().ToString('N'))
$failures = [System.Collections.Generic.List[string]]::new()
$passed = 0

$validLedger = @'
# Independent state fixture
Status: APPROVED

- [x] T004 — Historical delivery without modern fields.
- [x] T004b — Delivered suffixed task.
  Depends on: T004
- [ ] T005 — Selected bounded task.
  Depends on: T004b, 9002:T001
'@
$activeRow = '| MAINT-9001 | maintenance | 9001-state-fixture | IN_PROGRESS | MAINT-9002 |'
$dependencyRow = '| MAINT-9002 | maintenance | 9002-dependency-fixture | COMPLETE | M0 |'
$validRows = @('| M0 | 0 | 0000-project-foundation | COMPLETE | none |', $activeRow, $dependencyRow)

function Write-FixtureFile([string]$Path, [string]$Text) {
    [void][System.IO.Directory]::CreateDirectory((Split-Path -Parent $Path))
    [System.IO.File]::WriteAllText($Path, $Text)
}

function New-StateFixture([string]$Name, [hashtable]$Changes) {
    $settings = @{
        Ledger = $validLedger; Rows = $validRows; Task = '9001:T005'; Phase = 'implementation'
        Branch = 'chore/state-fixture'; Base = '260de38'; Checkpoint = 'none'; BlockedBy = 'none'
        SpecStatus = 'APPROVED'; PlanStatus = 'APPROVED'; ExecutionHost = ''
    }
    foreach ($key in $Changes.Keys) {
        if (-not $settings.ContainsKey($key)) { throw "Unknown fixture setting: $key" }
        $settings[$key] = $Changes[$key]
    }
    $path = Join-Path $fixtureRoot $Name
    foreach ($relative in @('AGENTS.md', '.specify/memory/constitution.md', 'ROADMAP.md', 'FEATURES.md',
                            '.agents/protocols/next.md', '.specify/templates/task-template.md',
                            'docs/architecture/overview.md', 'docs/decisions/ADR-0012-resumable-task-protocol.md',
                            '.specify/specs/0000-project-foundation/README.md')) {
        Write-FixtureFile (Join-Path $path $relative) "# Independent fixture context`n"
    }
    $bundle = Join-Path $path '.specify/specs/9001-state-fixture'
    Write-FixtureFile (Join-Path $bundle 'spec.md') "# Fixture spec`nStatus: $($settings.SpecStatus)`n"
    Write-FixtureFile (Join-Path $bundle 'plan.md') "# Fixture plan`nStatus: $($settings.PlanStatus)`n"
    Write-FixtureFile (Join-Path $bundle 'research.md') "# Fixture research`n"
    Write-FixtureFile (Join-Path $bundle 'tasks.md') $settings.Ledger
    $dependencyBundle = Join-Path $path '.specify/specs/9002-dependency-fixture'
    foreach ($file in @('spec.md', 'plan.md', 'research.md')) {
        Write-FixtureFile (Join-Path $dependencyBundle $file) "# Independent historical fixture`n"
    }
    Write-FixtureFile (Join-Path $dependencyBundle 'tasks.md') "Status: COMPLETE`n- [x] T001 — Delivered prerequisite.`n"
    Write-FixtureFile (Join-Path $path 'MILESTONES.md') (@'
# Fixture milestones
## Execution index
| Work item | Phase | Feature | State | Depends on |
|---|---|---|---|---|
'@ + "`n" + ($settings.Rows -join "`n") + "`n")
    Write-FixtureFile (Join-Path $path 'PROJECT_STATUS.md') @"
# Fixture checkpoint
## Execution checkpoint
- Milestone: MAINT-9001
- Feature: 9001-state-fixture
- Task: $($settings.Task)
$(if ($settings.ExecutionHost) { "- Execution host: $($settings.ExecutionHost)" })
- Phase: $($settings.Phase)
- Branch: $($settings.Branch)
- Integration base: $($settings.Base)
- Checkpoint: $($settings.Checkpoint)
- Blocked by: $($settings.BlockedBy)
- Resume: execute only the selected fixture task or its recorded recovery.
"@
    return $path
}

function Assert-StateFixture(
    [string]$Name, [hashtable]$Changes, [int]$ExitCode = 1,
    [bool]$Consistent = $false, [bool]$Ready = $false,
    [string]$ErrorLike = '', [string]$BlockerLike = '', [switch]$RequireReady
) {
    try {
        $path = New-StateFixture $Name $Changes
        $arguments = @('-NoProfile', '-NonInteractive', '-File', $checker, '-Root', $path, '-Json')
        if ($RequireReady) { $arguments += '-RequireReady' }
        $output = @(& $pwsh @arguments 2>&1)
        $actualExit = $LASTEXITCODE
        $state = try { ($output -join "`n") | ConvertFrom-Json } catch { $null }
        if ($null -eq $state) { throw "exit $actualExit, output is not JSON:`n$($output -join "`n")" }
        if ($actualExit -ne $ExitCode) { throw "exit $actualExit, expected $ExitCode; $($output -join ' ')" }
        if ($state.consistent -isnot [bool] -or $state.ready -isnot [bool]) { throw 'JSON state/readiness must be booleans.' }
        if ($state.consistent -ne $Consistent -or $state.ready -ne $Ready) {
            throw "consistent=$($state.consistent), ready=$($state.ready); expected $Consistent/$Ready"
        }
        $selected = if ($Changes.ContainsKey('Task')) { $Changes.Task } else { '9001:T005' }
        if ($selected -eq 'none') {
            if ($null -ne $state.selectedTask) { throw 'Idle checkpoint must have no selected task.' }
        }
        elseif ($state.selectedTask -cne $selected) { throw 'Checker lost or changed the selected qualified task ID.' }
        if ($state.consistent -and @($state.errors).Count -ne 0) { throw 'Consistent state contains errors.' }
        if (-not $state.consistent -and @($state.errors).Count -eq 0) { throw 'Inconsistent state has no diagnostic.' }
        if ($state.ready -and (-not $state.consistent -or @($state.blockers).Count -ne 0)) {
            throw 'Ready state violates consistency/blocker invariants.'
        }
        if ($state.consistent -and ($state.tasks -ne 4 -or $state.workItems -ne 3)) {
            throw 'Valid fixture lost a suffixed task, qualified dependency, or historical work item.'
        }
        if ($ErrorLike -and ($state.errors -join "`n") -notlike "*$ErrorLike*") {
            throw "Missing error '$ErrorLike': $($state.errors -join '; ')"
        }
        if ($BlockerLike -and ($state.blockers -join "`n") -notlike "*$BlockerLike*") {
            throw "Missing blocker '$BlockerLike': $($state.blockers -join '; ')"
        }
        $script:passed++
        Write-Output "PASS: $Name"
    }
    catch {
        $script:failures.Add("${Name}: $($_.Exception.Message)")
    }
}

$exitCode = 0
try {
    Assert-StateFixture 'valid-suffixed-and-qualified' @{} -ExitCode 0 -Consistent $true -Ready $true -RequireReady
    $tagged = @'
- [x] T004 — Setup.
  Host: windows
  Depends on: none
- [ ] T004b — Mac probe.
  Host: mac
  Depends on: T004
- [ ] T005 — Independent work.
  Host: any
  Depends on: T004, 9002:T001
'@
    Assert-StateFixture 'host-independent' @{ Ledger = $tagged; ExecutionHost = 'windows' } -ExitCode 0 -Consistent $true -Ready $true
    Assert-StateFixture 'host-mac-replay' @{ Ledger = $tagged; ExecutionHost = 'mac'; Task = '9001:T004b' } -ExitCode 0 -Consistent $true -Ready $true
    Assert-StateFixture 'host-publication' @{ Ledger = $tagged.Replace('[ ] T005','[x] T005'); ExecutionHost = 'windows'; Phase = 'publication' } -ExitCode 0 -Consistent $true -Ready $true
    Assert-StateFixture 'host-wrong-replay' @{ Ledger = $tagged; ExecutionHost = 'mac' } -ErrorLike 'Unexpected selection'
    Assert-StateFixture 'host-unknown' @{ Ledger = $tagged; ExecutionHost = 'linux' } -ErrorLike 'Invalid or duplicate execution host'
    Assert-StateFixture 'host-missing' @{ Ledger = $tagged } -ErrorLike 'Unknown execution host'
    Assert-StateFixture 'host-unmet' @{ Ledger = $tagged.Replace('T004, 9002','T004b, 9002'); ExecutionHost = 'windows' } -ExitCode 0 -Consistent $true -BlockerLike 'requires 9001:T004b'
    foreach ($mark in '!','~') {
        Assert-StateFixture "host-barrier-$mark" @{ Ledger = $tagged.Replace('[ ] T004b',"[$mark] T004b"); ExecutionHost = 'windows' } -ErrorLike 'Unexpected selection'
    }
    Assert-StateFixture 'host-approval' @{ Ledger = $tagged.Replace('Host: mac',"Host: mac`n  Approval: pending"); ExecutionHost = 'windows' } -ErrorLike 'Unexpected selection'
    Assert-StateFixture 'host-cycle' @{ Ledger = $tagged.Replace('Depends on: none','Depends on: T004b'); ExecutionHost = 'windows' } -ErrorLike 'out-of-order dependency'
    foreach ($bad in 'Host: mac-ui','Host: windows-gpu','Host: Mac','Host: linux','',"Host: mac`n  Host: windows") {
        Assert-StateFixture "host-tag-$script:passed" @{ Ledger = $tagged.Replace('Host: mac',$bad); ExecutionHost = 'windows' } -ErrorLike 'exactly one Host'
    }
    Assert-StateFixture 'selected-suffixed-task' @{ Task = '9001:T004b'; Phase = 'publication' } -ExitCode 0 -Consistent $true -Ready $true
    Assert-StateFixture 'unknown-task-dependency' @{ Ledger = $validLedger.Replace('T004b, 9002:T001', 'T999') } -ErrorLike 'Unknown task dependency'
    Assert-StateFixture 'unknown-work-dependency' @{ Rows = @($validRows[0], $activeRow.Replace('MAINT-9002 |', 'M99 |'), $dependencyRow) } -ErrorLike 'Unknown work-item dependency'

    # Each malformed entry sits between valid tasks: it cannot be silently dropped.
    foreach ($entry in @(
        @{ Name = 'invalid-task-mark'; Line = '- [q] T004c — Invalid mark.' },
        @{ Name = 'invalid-task-id'; Line = '- [ ] T04c — Invalid ID.' },
        @{ Name = 'indented-task'; Line = '  - [ ] T004c — Invalid indentation.' },
        @{ Name = 'invalid-task-list'; Line = '* [ ] T004c — Invalid list marker.' },
        @{ Name = 'missing-task-checkbox'; Line = '- T004c — Missing checkbox.' },
        @{ Name = 'missing-task-list'; Line = '[ ] T004c — Missing list marker.' }
    )) {
        Assert-StateFixture $entry.Name @{ Ledger = $validLedger.Replace('- [ ] T005', $entry.Line + "`n- [ ] T005") } -ErrorLike 'Malformed task candidate'
    }
    foreach ($entry in @(
        @{ Name = 'invalid-index-id'; Row = '| MAINT-900x | maintenance | 9003-malformed | IN_PROGRESS | none |'; Error = 'Invalid work-item ID' },
        @{ Name = 'invalid-index-columns'; Row = '| M3 | 3 | 9003-malformed | IN_PROGRESS |'; Error = 'Malformed execution-index row' },
        @{ Name = 'missing-index-pipes'; Row = 'M3 3 9003-malformed IN_PROGRESS none'; Error = 'Malformed execution-index row' },
        @{ Name = 'invalid-index-phase'; Row = '| M3 | | 9003-malformed | IN_PROGRESS | none |'; Error = 'Invalid execution-index phase' }
    )) {
        Assert-StateFixture $entry.Name @{ Rows = @($validRows) + @($entry.Row) } -ErrorLike $entry.Error
    }

    foreach ($entry in @(
        @{ Name = 'duplicate-dependency-fields'; Field = "  Depends on: T004b`n  Depends on: 9002:T001"; Error = 'Duplicate Depends on fields' },
        @{ Name = 'duplicate-normalized-dependency'; Field = '  Depends on: T004b, 9001:T004b'; Error = 'Duplicate Task dependency' },
        @{ Name = 'empty-dependency-field'; Field = '  Depends on:'; Error = 'Invalid Task dependency' },
        @{ Name = 'malformed-dependency-field'; Field = '  Depends on T004b'; Error = 'Malformed Depends on field' },
        @{ Name = 'prose-dependency-field'; Field = '  Depends on: T004b approval'; Error = 'Invalid Task dependency' },
        @{ Name = 'unsupported-prerequisites'; Field = '  Prerequisites: T999'; Error = 'Unsupported Prerequisites task field' }
    )) {
        Assert-StateFixture $entry.Name @{ Ledger = $validLedger.Replace('  Depends on: T004b, 9002:T001', $entry.Field) } -ErrorLike $entry.Error
    }
    Assert-StateFixture 'duplicate-work-dependencies' @{ Rows = @($validRows[0], $activeRow.Replace('MAINT-9002 |', 'MAINT-9002, MAINT-9002 |'), $dependencyRow) } -ErrorLike 'Duplicate Work-item dependency'
    Assert-StateFixture 'task-cycle' @{ Ledger = $validLedger.Replace('- [x] T004 — Historical delivery without modern fields.', "- [x] T004 — Historical delivery without modern fields.`n  Depends on: T005") } -ErrorLike 'Task dependency cycle'
    Assert-StateFixture 'work-item-cycle' @{ Rows = @($validRows[0], $activeRow, $dependencyRow.Replace('M0 |', 'MAINT-9001 |')) } -ErrorLike 'Work-item dependency cycle'
    Assert-StateFixture 'falsely-complete-index' @{ Rows = @($validRows[0], $activeRow.Replace('IN_PROGRESS', 'COMPLETE'), $dependencyRow) } -ErrorLike 'COMPLETE with incomplete tasks'
    Assert-StateFixture 'falsely-complete-ledger' @{ Ledger = $validLedger.Replace('Status: APPROVED', 'Status: APPROVED; COMPLETE') } -ErrorLike 'Ledger completion header contradicts'
    Assert-StateFixture 'skip-earlier-task' @{ Ledger = $validLedger.Replace('- [x] T004b', '- [ ] T004b') } -ErrorLike 'skips incomplete earlier tasks'

    $waiting = @{ Ledger = $validLedger.Replace('- [ ] T005', '- [!] T005'); Phase = 'awaiting_verification'; BlockedBy = 'Witness the fixture acceptance scenario.' }
    Assert-StateFixture 'waiting-is-consistent' $waiting -ExitCode 0 -Consistent $true -BlockerLike 'awaiting_verification'
    Assert-StateFixture 'waiting-is-not-ready' $waiting -Consistent $true -RequireReady -BlockerLike 'awaiting_verification'
    Assert-StateFixture 'waiting-needs-unblock-condition' @{ Phase = 'awaiting_approval' } -ErrorLike 'requires an explicit unblock condition'
    Assert-StateFixture 'blocked-ledger-stops-readiness' @{ Ledger = $validLedger.Replace('- [ ] T005', '- [!] T005') } -ExitCode 0 -Consistent $true -BlockerLike 'blocked in its ledger'
    Assert-StateFixture 'draft-index-cannot-claim-ready' @{ Rows = @($validRows[0], $activeRow.Replace('IN_PROGRESS', 'DRAFT'), $dependencyRow) } -ExitCode 0 -Consistent $true -BlockerLike 'is DRAFT'
    Assert-StateFixture 'draft-spec-cannot-claim-ready' @{ SpecStatus = 'DRAFT' } -ExitCode 0 -Consistent $true -BlockerLike 'DRAFT status'
    Assert-StateFixture 'draft-plan-cannot-claim-ready' @{ PlanStatus = 'DRAFT' } -ExitCode 0 -Consistent $true -BlockerLike 'DRAFT status'
    Assert-StateFixture 'draft-ledger-cannot-claim-ready' @{ Ledger = $validLedger.Replace('Status: APPROVED', 'Status: DRAFT') } -ExitCode 0 -Consistent $true -BlockerLike 'DRAFT status'

    Assert-StateFixture 'completed-publication-recovery' @{
        Ledger = $validLedger.Replace('- [ ] T005', '- [x] T005'); Phase = 'publication'
        Rows = @($validRows[0], $activeRow.Replace('IN_PROGRESS', 'COMPLETE'), $dependencyRow)
        Base = 'origin/main~1'; Checkpoint = 'HEAD^'
    } -ExitCode 0 -Consistent $true -Ready $true -RequireReady
    Assert-StateFixture 'completed-task-needs-publication' @{ Ledger = $validLedger.Replace('- [ ] T005', '- [x] T005') } -ErrorLike 'publication recovery checkpoint'
    Assert-StateFixture 'active-branch-cannot-be-none' @{ Branch = 'none' } -ErrorLike 'Branch may be none only'
    Assert-StateFixture 'invalid-branch-syntax' @{ Branch = 'chore/bad..branch' } -ErrorLike 'Invalid checkpoint Branch'
    Assert-StateFixture 'invalid-integration-base' @{ Base = 'base from yesterday' } -ErrorLike 'Invalid checkpoint Integration base'
    Assert-StateFixture 'invalid-checkpoint-commitish' @{ Checkpoint = 'unknown' } -ErrorLike 'Invalid checkpoint Checkpoint'
    Assert-StateFixture 'idle-without-branch-or-task' @{ Phase = 'idle'; Task = 'none'; Branch = 'none'; Base = 'none' } -ExitCode 0 -Consistent $true -BlockerLike 'idle'

    Assert-StateFixture 'duplicate-status-approved-then-complete' @{
        Ledger = $validLedger.Replace('Status: APPROVED', "Status: APPROVED`nStatus: COMPLETE")
    } -ErrorLike 'Duplicate Status records'
    Assert-StateFixture 'duplicate-status-complete-then-approved' @{
        Ledger = $validLedger.Replace('Status: APPROVED', "Status: COMPLETE`nStatus: APPROVED")
    } -ErrorLike 'Duplicate Status records'
    Assert-StateFixture 'duplicate-selected-spec-status' @{ SpecStatus = "APPROVED`nStatus: DRAFT" } -ErrorLike 'Duplicate Status records'
    Assert-StateFixture 'duplicate-selected-plan-status' @{ PlanStatus = "DRAFT`nStatus: APPROVED" } -ErrorLike 'Duplicate Status records'
    Assert-StateFixture 'empty-ledger-status' @{ Ledger = $validLedger.Replace('Status: APPROVED', 'Status:') } -ErrorLike 'Malformed Status record'
    Assert-StateFixture 'invalid-selected-spec-status' @{ SpecStatus = 'approved' } -ErrorLike 'Malformed Status record'
    Assert-StateFixture 'malformed-selected-plan-status' @{ PlanStatus = "APPROVED`n  Status DRAFT" } -ErrorLike 'Malformed Status record'
    Assert-StateFixture 'over-long-evidence-line' @{ Ledger = $validLedger.Replace('- [x] T004b — Delivered suffixed task.', "- [x] T004b — Delivered suffixed task.`n  Evidence: $('x' * 801)") } -ErrorLike 'Line over 800 characters'
    Assert-StateFixture 'completed-task-pending-pr' @{ Ledger = $validLedger.Replace('- [x] T004b — Delivered suffixed task.', "- [x] T004b — Delivered suffixed task.`n  PR: [#1](https://example.invalid/1)`n  PR: pending.") } -ErrorLike 'has a pending or duplicate PR line'
    Assert-StateFixture 'evidence-line-at-limit' @{ Ledger = $validLedger.Replace('- [x] T004b — Delivered suffixed task.', "- [x] T004b — Delivered suffixed task.`n$('x' * 800)") } -ExitCode 0 -Consistent $true -Ready $true
    Assert-StateFixture 'historical-ledger-without-status' @{ Ledger = $validLedger.Replace('Status: APPROVED', '') } -ExitCode 0 -Consistent $true -Ready $true

    if ($failures.Count -gt 0) { throw ($failures -join "`n") }
    Write-Output "Project-state fixtures passed: $passed"
}
catch {
    Write-Output "FAIL: $($_.Exception.Message)"
    $exitCode = 1
}
finally {
    if (Test-Path -LiteralPath $fixtureRoot) { Remove-Item -LiteralPath $fixtureRoot -Recurse -Force }
}
exit $exitCode
