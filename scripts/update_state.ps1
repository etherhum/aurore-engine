#Requires -Version 7.2
<#
.SYNOPSIS
  Generate the derived project state from the feature ledgers (ADR-0039 Decision 3).
.DESCRIPTION
  Ledgers (`.specify/specs/<id>/tasks.md`) own task state. This script derives:
  - the MILESTONES execution-index `State` column: COMPLETE exactly when every
    task of the row's feature is `[x]`; a falsely COMPLETE row becomes IN_PROGRESS;
    other values (DRAFT, IN_PROGRESS, BLOCKED, VALIDATION_PENDING) are kept;
  - the FEATURES checkboxes of the IDs named by a ledger's `Feature-ID:` header:
    `[x]` exactly when every task of that ledger is `[x]`;
  - the PROJECT_STATUS checkpoint block and its "Next allowed action" line.
    Milestone and Feature follow the single IN_PROGRESS index row. For legacy ledgers the task is
    the given -Task, or the current one while it is open or in `publication`,
    or else the first open task. Resume and the next action are generated
    unless -Resume is given or the checkpoint is blocked.

  Tagged ledgers use ADR-0048. -Preview reports the local choice without writing.
  Supply -ExecutionHost windows or mac to simulate a preview or record a new
  selection. Checks replay the recorded host. -AfterMerge acknowledges a verified
  publication merge. This offline script never contacts GitHub.

  -Check writes nothing and exits 1 when any generated content differs; the
  `Last updated:` date is ignored by the comparison and refreshed only when
  something else changes. Generated regions must never be edited by hand.
.EXAMPLE
  pwsh -NoProfile -File scripts/update_state.ps1 -Task 0040:T002 -Phase implementation -Branch feature/0040-generated-state -Base (git rev-parse origin/main)
.EXAMPLE
  pwsh -NoProfile -File scripts/update_state.ps1 -Check
#>
[CmdletBinding()]
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [string]$Task,
    [string]$ExecutionHost,
    [switch]$Preview,
    [switch]$AfterMerge,
    [ValidateSet('', 'selection', 'implementation', 'validation', 'publication', 'awaiting_approval', 'awaiting_verification', 'blocked', 'idle')]
    [string]$Phase = '',
    [string]$Branch,
    [string]$Base,
    [string]$BlockedBy,
    [string]$Resume,
    [string]$Today = (Get-Date -Format 'yyyy-MM-dd'),
    [switch]$Check,
    [switch]$Json
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/task_selection.ps1"
if ($AfterMerge -and !$Preview -and !($Phase -eq 'implementation' -and $Task -and $Branch -and $Base)) {
    throw '-AfterMerge requires a preview or an explicit new implementation checkpoint'
}

function Read-Text([string]$Relative) { [System.IO.File]::ReadAllText((Join-Path $Root $Relative)) }
function Get-Ledger([string]$Feature) {
    $path = Join-Path $Root ".specify/specs/$Feature/tasks.md"
    if (-not (Test-Path -LiteralPath $path)) { return $null }
    $text = [System.IO.File]::ReadAllText($path)
    $tasks = @([regex]::Matches($text, '(?m)^- \[(?<mark>[ x~!v])\] (?<id>T[0-9]{3,}[a-z]?)[ \t]+(?:—|-)[ \t]*(?<title>[^\r\n]*)') |
        ForEach-Object { [pscustomobject]@{ Id = "$($Feature.Substring(0, 4)):$($_.Groups['id'].Value)"; Mark = $_.Groups['mark'].Value; Title = $_.Groups['title'].Value.Trim() } })
    $ids = @()
    $header = [regex]::Match($text, '(?m)^Feature-ID:[ \t]*(?<ids>[^\r\n]+)$')
    if ($header.Success) { $ids = @($header.Groups['ids'].Value.Split(',') | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
    [pscustomobject]@{ Tasks = $tasks; HostMap = Get-TaskHostMap $text $Feature; FeatureIds = $ids; AllDone = ($tasks.Count -gt 0 -and @($tasks | Where-Object Mark -ne 'x').Count -eq 0) }
}
function Strip-Date([string]$Text) { [regex]::Replace($Text, '(?m)^Last updated: [^\r\n]*', 'Last updated: <date>') }

$original = @{}
$updated = @{}
foreach ($file in @('MILESTONES.md', 'FEATURES.md', 'PROJECT_STATUS.md')) { $original[$file] = Read-Text $file; $updated[$file] = $original[$file] }

# 1. Execution index states.
$rows = [System.Collections.Generic.List[object]]::new()
$ledgers = @{}
$milestones = $updated['MILESTONES.md']
$indexMatch = [regex]::Match($milestones, '(?ms)^## Execution index\s*\r?\n(.*?)(?=^## |\z)')
if (-not $indexMatch.Success) { throw 'MILESTONES.md has no Execution index section.' }
$index = $indexMatch.Groups[1].Value
$newIndex = [regex]::Replace($index, '(?m)^\|[ \t]*(?<id>M[0-9]+|MAINT-[0-9]{4})[ \t]*\|[ \t]*(?<phase>[^|]*?)[ \t]*\|[ \t]*(?<feature>[^|]*?)[ \t]*\|[ \t]*(?<state>[^|]*?)[ \t]*\|(?<rest>[^\r\n]*)$', {
    param($m)
    $feature = $m.Groups['feature'].Value
    $state = $m.Groups['state'].Value
    $ledger = Get-Ledger $feature
    $new = $state
    if ($null -ne $ledger) {
        $ledgers[$feature] = $ledger
        if ($ledger.AllDone) { $new = 'COMPLETE' } elseif ($state -eq 'COMPLETE') { $new = 'IN_PROGRESS' }
    }
    $deps = @($m.Groups['rest'].Value.Trim().Trim('|').Split(',') | ForEach-Object { $_.Trim() } | Where-Object { $_ -and $_ -ne 'none' })
    $rows.Add([pscustomobject]@{ Id = $m.Groups['id'].Value; Feature = $feature; State = $new; Depends = $deps })
    "| $($m.Groups['id'].Value) | $($m.Groups['phase'].Value) | $feature | $new |$($m.Groups['rest'].Value)"
})
$updated['MILESTONES.md'] = $milestones.Substring(0, $indexMatch.Groups[1].Index) + $newIndex + $milestones.Substring($indexMatch.Groups[1].Index + $index.Length)

# 2. FEATURES checkboxes for ledgers with a Feature-ID header.
$features = $updated['FEATURES.md']
foreach ($ledger in $ledgers.Values) {
    foreach ($id in $ledger.FeatureIds) {
        $mark = if ($ledger.AllDone) { 'x' } else { ' ' }
        $features = [regex]::Replace($features, "(?m)^- \[[ x]\] $([regex]::Escape($id))\b", "- [$mark] $id")
    }
}
$updated['FEATURES.md'] = $features

# 3. Checkpoint.
$status = $updated['PROJECT_STATUS.md']
$fields = [ordered]@{}
foreach ($key in @('Milestone', 'Feature', 'Task', 'Phase', 'Branch', 'Integration base', 'Checkpoint', 'Blocked by', 'Resume')) {
    $m = [regex]::Match($status, '(?m)^- ' + [regex]::Escape($key) + ':[ \t]*(?<v>[^\r\n]*)$')
    if (-not $m.Success) { throw "PROJECT_STATUS has no '$key' field." }
    $fields[$key] = $m.Groups['v'].Value.Trim()
}
$effectivePhase = if ($Phase) { $Phase } else { $fields['Phase'] }
$active = @($rows | Where-Object State -eq 'IN_PROGRESS')
$held = @($rows | Where-Object Id -eq $fields['Milestone'])
# A task in publication keeps its milestone even when its PR completes the ledger.
if ($effectivePhase -eq 'publication' -and $held.Count -eq 1 -and -not ($Task -and -not $Task.StartsWith("$($held[0].Feature.Substring(0, 4)):"))) {
    $active = @($held[0])
}
# With nothing in progress, the first PLANNED milestone whose dependencies are
# COMPLETE opens (ADR-0039 Decision 6: `/objective` registered and approved it).
if ($active.Count -eq 0) {
    $ready = @($rows | Where-Object { $_.State -eq 'PLANNED' -and @($_.Depends | Where-Object { $dep = $_; @($rows | Where-Object { $_.Id -eq $dep -and $_.State -eq 'COMPLETE' }).Count -eq 0 }).Count -eq 0 } | Select-Object -First 1)
    if ($ready.Count -eq 1) {
        $ready[0].State = 'IN_PROGRESS'
        $updated['MILESTONES.md'] = [regex]::Replace($updated['MILESTONES.md'], "(?m)^(\|[ \t]*$([regex]::Escape($ready[0].Id))[ \t]*\|[^|\r\n]*\|[^|\r\n]*\|[ \t]*)PLANNED([ \t]*\|)", '${1}IN_PROGRESS${2}')
        $active = @($ready[0])
        $fields['Milestone'] = $ready[0].Id
    }
}
if ($active.Count -ge 1) {
    $chosen = @($active | Where-Object Id -eq $fields['Milestone'])
    $row = if ($chosen.Count -eq 1) { $chosen[0] } else { $active[0] }
    $fields['Milestone'] = $row.Id
    $fields['Feature'] = $row.Feature
}
$ledger = $ledgers[$fields['Feature']]
$tasks = @(if ($ledger) { $ledger.Tasks })
$current = @($tasks | Where-Object Id -eq $fields['Task'])
$tagged = $ledger -and $ledger.HostMap.Count
$required = ''
if ($tagged) {
    $recorded = Get-RecordedHost $status
    if (!$PSBoundParameters.ContainsKey('ExecutionHost')) {
        $ExecutionHost = if (!$Preview -and !$AfterMerge -and $recorded) { $recorded } elseif ($IsWindows) { 'windows' } elseif ($IsMacOS) { 'mac' }
    }
    if ($ExecutionHost -cnotin 'windows','mac') { throw "Unknown execution host '$ExecutionHost'" }
    $completed = @{}
    foreach ($book in $ledgers.Values) {
        foreach ($item in $book.Tasks) { if ($item.Mark -eq 'x') { $completed[$item.Id] = $true } }
    }
    $pin = $fields['Phase'] -in 'implementation','validation','blocked','awaiting_approval','awaiting_verification' -or
        ($fields['Phase'] -eq 'publication' -and !$AfterMerge)
    if ($pin -and $Task -and $Task -ne $fields['Task']) { throw "Recover $($fields['Task']) first" }
    if ($Preview) {
        if ($pin) {
            $choice = [pscustomobject]@{
                Id = $fields['Task']
                Required = $ledger.HostMap[$fields['Task']].Required
                Reason = "recover $($fields['Phase']) first"
            }
        }
        else { $choice = Resolve-HostTask $tasks $ledger.HostMap $completed $ExecutionHost }
        if (!$choice) { Write-Output 'No open task in this milestone.'; return }
        if ($Json) { $choice | ConvertTo-Json }
        else { Write-Output "$($choice.Id) [Host: $($choice.Required)] $($choice.Reason)" }
        return
    }
    $replay = if ($effectivePhase -eq 'publication') { $fields['Task'] } else { '' }
    $choice = Resolve-HostTask $tasks $ledger.HostMap $completed $ExecutionHost $replay
    if (!$choice) { throw 'No open task in this milestone.' }
    if ($pin -and $choice.Id -ne $fields['Task']) { throw "Recover $($fields['Task']) first" }
    if ($Task -and $Task -cne $choice.Id) { throw "Expected $($choice.Id) on $ExecutionHost, got $Task" }
    if ($choice.Reason -and $effectivePhase -notin 'blocked','awaiting_approval','awaiting_verification') {
        throw "$($choice.Id) $($choice.Reason)"
    }
    $Task = $choice.Id
    $required = $choice.Required
    if (!$recorded) {
        $status = [regex]::Replace($status, '(?m)^- Task: [^\r\n]*', "`$0`n- Execution host: $ExecutionHost")
    }
    $fields['Execution host'] = $ExecutionHost
}
elseif ($Preview) {
    Write-Output 'Untagged ledger. Follow strict order and recover the checkpoint first.'
    return
}
else { $status = [regex]::Replace($status, '(?m)^- Execution host: [^\r\n]*\r?\n', '') }
$firstOpen = @($tasks | Where-Object Mark -ne 'x' | Select-Object -First 1)
if ($Task) { $fields['Task'] = $Task }
elseif ($current.Count -eq 1 -and ($current[0].Mark -ne 'x' -or ($(if ($Phase) { $Phase } else { $fields['Phase'] })) -eq 'publication')) { }
elseif ($firstOpen.Count -eq 1) { $fields['Task'] = $firstOpen[0].Id; if (-not $Phase) { $fields['Phase'] = 'selection' } }
if ($Phase) { $fields['Phase'] = $Phase }
if ($PSBoundParameters.ContainsKey('Branch')) { $fields['Branch'] = $Branch }
if ($PSBoundParameters.ContainsKey('Base')) { $fields['Integration base'] = $Base }
if ($PSBoundParameters.ContainsKey('BlockedBy')) { $fields['Blocked by'] = $BlockedBy }

$selected = @($tasks | Where-Object Id -eq $fields['Task'])
$title = if ($selected.Count -eq 1) { $selected[0].Title.TrimEnd('.') } else { '' }
$label = if ($title) { "$($fields['Task']) ($title)" } else { $fields['Task'] }
if ($tagged) { $label += " [Host: $required]" }
$after = @()
if ($selected.Count -eq 1) {
    $position = [array]::IndexOf($tasks, $selected[0])
    $after = @($tasks | Select-Object -Skip ($position + 1) | Where-Object Mark -ne 'x' | Select-Object -First 1)
}
$successor = 'the next milestone registered by `/objective`, or report the boundary and stop'
if ($tagged -and !$ledger.AllDone) { $successor = 'run `scripts/update_state.ps1 -Preview -AfterMerge` on the current host' }
elseif ($after.Count -eq 1) { $successor = "$($after[0].Id) ($($after[0].Title.TrimEnd('.')))" }
else {
    $planned = @($rows | Where-Object State -eq 'PLANNED' | Select-Object -First 1)
    if ($planned.Count -eq 1) {
        $plannedTasks = @(if ($ledgers[$planned[0].Feature]) { $ledgers[$planned[0].Feature].Tasks })
        $plannedFirst = @($plannedTasks | Where-Object Mark -ne 'x' | Select-Object -First 1)
        if ($plannedFirst.Count -eq 1) { $successor = "$($planned[0].Id) opens with $($plannedFirst[0].Id) ($($plannedFirst[0].Title.TrimEnd('.')))" }
    }
}
$next = switch ($fields['Phase']) {
    'publication' {
        $pr = "$($fields['Task'])'s open PR"
        if ($tagged) { $pr += " [Host: $required]" }
        "deliver $pr with ``scripts/deliver.ps1`` (branch ``$($fields['Branch'])``); once it is MERGED, $successor."
    }
    'selection' { "start $label." }
    'idle' { 'nothing is selected; wait for the human''s next objective.' }
    default { "continue $label on branch ``$($fields['Branch'])``." }
}
if ($PSBoundParameters.ContainsKey('Resume')) { $fields['Resume'] = $Resume }
elseif ($fields['Blocked by'] -eq 'none') { $fields['Resume'] = "Run ``/next``: $next" }
foreach ($key in $fields.Keys) {
    $value = $fields[$key] -replace '\$', '$$$$'
    $status = [regex]::Replace($status, '(?m)^- ' + [regex]::Escape($key) + ':[^\r\n]*$', "- ${key}: $value")
}
if ($fields['Blocked by'] -eq 'none' -and -not $PSBoundParameters.ContainsKey('Resume')) {
    $action = ("**Only allowed action:** ``/next`` — $next") -replace '\$', '$$$$'
    $status = [regex]::Replace($status, '(?m)^\*\*Only allowed action:\*\*[^\r\n]*$', $action)
}
$updated['PROJECT_STATUS.md'] = $status

# 4. Compare (ignoring the date) and write.
$changed = @($updated.Keys | Where-Object { (Strip-Date $updated[$_]) -cne (Strip-Date $original[$_]) } | Sort-Object)
if (-not $Check) {
    foreach ($file in $changed) {
        $text = $updated[$file]
        if ($file -eq 'PROJECT_STATUS.md') { $text = [regex]::Replace($text, '(?m)^Last updated: [^\r\n]*', "Last updated: $Today") }
        [System.IO.File]::WriteAllText((Join-Path $Root $file), $text, [System.Text.UTF8Encoding]::new($false))
    }
}
$result = [ordered]@{ changed = $changed; checked = [bool]$Check; milestone = $fields['Milestone']; task = $fields['Task']; phase = $fields['Phase'] }
if ($Json) { $result | ConvertTo-Json -Depth 3 }
elseif ($changed.Count -eq 0) { Write-Output 'Generated state: up to date' }
elseif ($Check) { Write-Output "Generated state is stale in: $($changed -join ', '); run scripts/update_state.ps1" }
else { Write-Output "Generated state updated: $($changed -join ', ')" }
if ($Check -and $changed.Count -gt 0) { exit 1 }
