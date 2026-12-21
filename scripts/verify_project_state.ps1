#Requires -Version 7.2
[CmdletBinding()]
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [switch]$CheckTracked,
    [switch]$RequireReady,
    [switch]$Json
)

# Explicit Markdown protocol checks, not architecture inference or a second ledger.
# Supported grammar (case-sensitive protocol tokens; prose is not approval):
# - Execution index: one five-column pipe table, headed Work item | Phase |
#   Feature | State | Depends on. IDs are M<number> or MAINT-<four digits>;
#   phases are numeric with an optional lowercase suffix/hyphen qualifier,
#   or maintenance. Dependency cells are none or comma-separated work IDs.
# - Task records: unindented '- [mark] T<at least three digits>[a-z] objective'.
#   Marks are space, ~, !, v, x. All identifiable checklist/task candidates
#   must follow this syntax; malformed records must not disappear from order.
# - An optional single indented 'Depends on: none' or comma-separated ID list
#   belongs to its preceding task. Local IDs and NNNN:Tnnn[suffix] references
#   are supported. Prerequisites fields are rejected, not interpreted as prose.
#   Historical ledgers need not acquire the rest of the modern task template.
#   Status is optional for historical documents; when present it is one
#   unindented 'Status: TOKEN' record (DRAFT, APPROVED, IN_PROGRESS,
#   VALIDATION_PENDING, BLOCKED, COMPLETE, or DONE), with optional trailing prose.
#   Duplicate/malformed records fail even if their first value appears legal.
# - Checkpoint task IDs are qualified; Branch is a Git-style branch name.
#   Integration base/Checkpoint accept hashes or named refs with optional ~N/^N
#   ancestry suffixes, not descriptions. Checkpoint may be none; Branch and
#   Integration base may be none only when idle with no selected task.
# - Explicit DRAFT status in the selected index/spec/plan/ledger blocks readiness.
#   Waiting/blocked state is consistent if its unblock condition is recorded.
#   Consistency never implies readiness, and no approval is inferred from prose.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/task_selection.ps1"
$hostMaps = @{}
$executionHost = $null
$requiredHost = $null
$errors = [System.Collections.Generic.List[string]]::new()
$blockers = [System.Collections.Generic.List[string]]::new()
$workItems = @{}
$features = @{}
$tasks = @{}
$requiredFiles = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$checkpoint = @{}
$selectedTask = $null

function Read-ProtocolFile([string]$RelativePath) {
    [void]$requiredFiles.Add($RelativePath.Replace('\', '/'))
    $path = Join-Path $Root $RelativePath
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        $errors.Add("Missing protocol file: $RelativePath")
        return ''
    }
    return [System.IO.File]::ReadAllText($path)
}

function Read-ProtocolStatus([string]$Document, [string]$RelativePath) {
    $candidates = [regex]::Matches($Document, '(?im)^[ \t]*(?:[-+*][ \t]+)?(?:\*\*|__)?Status\b[^\r\n]*')
    if ($candidates.Count -gt 1) { $errors.Add("Duplicate Status records in $RelativePath") }
    foreach ($candidate in $candidates) {
        $field = [regex]::Match($candidate.Value, '^Status:[ \t]*(?<value>(?:DRAFT|APPROVED|IN_PROGRESS|VALIDATION_PENDING|BLOCKED|COMPLETE|DONE)\b[^\r\n]*)$')
        if (-not $field.Success) { $errors.Add("Malformed Status record in $RelativePath`: $($candidate.Value)") }
        else { $field.Groups['value'].Value.Trim() }
    }
}

function Read-Dependencies([string]$Text, [string]$Owner, [string]$Kind, [string]$FeatureId = '') {
    if ($Text -ceq 'none') { return }
    $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
    foreach ($entry in $Text.Split(',')) {
        $dependency = $entry.Trim()
        if ($Kind -eq 'Task' -and $dependency -cmatch '^T[0-9]{3,}[a-z]?$') {
            $dependency = "${FeatureId}:$dependency"
        }
        $pattern = if ($Kind -eq 'Task') { '^[0-9]{4}:T[0-9]{3,}[a-z]?$' }
                   else { '^(?:M[0-9]+|MAINT-[0-9]{4})$' }
        if ($dependency -cnotmatch $pattern) {
            $errors.Add("Invalid $Kind dependency in $Owner`: '$entry'")
        }
        elseif (-not $seen.Add($dependency)) {
            $errors.Add("Duplicate $Kind dependency in $Owner`: $dependency")
        }
        else { $dependency }
    }
}

function Test-ProtocolRef([string]$Value) {
    # Syntax only: do not resolve refs, mutate Git, or contact a remote.
    return $Value -cmatch '^[A-Za-z0-9][A-Za-z0-9._/-]*$' -and
        $Value -notmatch '(?:\.\.|//|(?:^|/)\.|\.(?:lock)(?:/|$)|[/.]$)' -and
        $Value -cnotin @('none', 'unknown', 'pending', 'TBD', 'null', 'n/a')
}

function Test-Commitish([string]$Value) {
    $match = [regex]::Match($Value, '^(?<ref>[A-Za-z0-9][A-Za-z0-9._/-]*)(?:[~^][0-9]*)*$')
    return $match.Success -and (Test-ProtocolRef $match.Groups['ref'].Value)
}

function Check-Cycles([hashtable]$Nodes, [string]$Kind) {
    $visited = @{}
    $active = @{}
    function Visit-ProtocolNode([string]$Id) {
        if ($active.ContainsKey($Id)) {
            $errors.Add("$Kind dependency cycle at $Id")
            return
        }
        if ($visited.ContainsKey($Id) -or -not $Nodes.ContainsKey($Id)) { return }
        $active[$Id] = $true
        foreach ($dependency in $Nodes[$Id].Dependencies) {
            Visit-ProtocolNode $dependency
        }
        [void]$active.Remove($Id)
        $visited[$Id] = $true
    }
    foreach ($id in $Nodes.Keys) { Visit-ProtocolNode $id }
}

try {
    $Root = (Resolve-Path -LiteralPath $Root).Path
    $status = Read-ProtocolFile 'PROJECT_STATUS.md'
    $milestones = Read-ProtocolFile 'MILESTONES.md'
    foreach ($file in @('AGENTS.md', '.specify/memory/constitution.md', 'ROADMAP.md', 'FEATURES.md',
                        '.agents/protocols/next.md', '.specify/templates/task-template.md',
                        'docs/architecture/overview.md', 'docs/decisions/ADR-0012-resumable-task-protocol.md')) {
        [void](Read-ProtocolFile $file)
    }

    $index = [regex]::Match($milestones, '(?ms)^## Execution index\s*\r?\n(.*?)(?=^## |\z)')
    if (-not $index.Success) { $errors.Add('MILESTONES.md has no Execution index section.') }
    $headerSeen = $false
    $separatorSeen = $false
    foreach ($line in ($index.Groups[1].Value -split '\r?\n')) {
        if ($line -notmatch '^\s*\|' -and $line -notmatch '^\s*(?:M\S*|MAINT\S*)\s*\|' -and
            $line -notmatch '^\s*(?:M[0-9]+|MAINT-\S+)[ \t]+\S+[ \t]+[0-9]{4}-') { continue }
        if ($line -notmatch '^\|.*\|\s*$') { $errors.Add("Malformed execution-index row: $line"); continue }
        $columns = @($line.Trim().Substring(1, $line.Trim().Length - 2).Split('|') | ForEach-Object { $_.Trim() })
        if (($columns -join '|') -ceq 'Work item|Phase|Feature|State|Depends on') {
            if ($headerSeen -or $workItems.Count -gt 0) { $errors.Add('Duplicate or misplaced execution-index header.') }
            $headerSeen = $true
            continue
        }
        if ($columns.Count -eq 5 -and @($columns | Where-Object { $_ -notmatch '^:?-{3,}:?$' }).Count -eq 0) {
            if (-not $headerSeen -or $separatorSeen -or $workItems.Count -gt 0) { $errors.Add('Misplaced execution-index separator.') }
            $separatorSeen = $true
            continue
        }
        if ($columns.Count -ne 5) { $errors.Add("Malformed execution-index row: $line"); continue }
        $id, $phase, $feature, $state, $dependencyText = $columns
        if ($id -cnotmatch '^(?:M[0-9]+|MAINT-[0-9]{4})$') { $errors.Add("Invalid work-item ID: $id"); continue }
        if ($workItems.ContainsKey($id)) { $errors.Add("Duplicate work-item ID: $id"); continue }
        if ($phase -cnotmatch '^(?:[0-9]+[a-z]?(?:-[a-z0-9]+)*|maintenance)$') { $errors.Add("Invalid execution-index phase in $id`: $phase") }
        if ($feature -cnotmatch '^[0-9]{4}-[a-z0-9]+(?:-[a-z0-9]+)*$') {
            $errors.Add("Invalid feature path in $id`: $feature"); continue
        }
        if ($features.ContainsKey($feature)) { $errors.Add("Duplicate indexed feature: $feature"); continue }
        if ($state -cnotin @('COMPLETE', 'IN_PROGRESS', 'PLANNED', 'VALIDATION_PENDING', 'DRAFT', 'BLOCKED')) {
            $errors.Add("Invalid work-item state for $id`: $state")
        }
        $dependencies = @(Read-Dependencies $dependencyText $id 'Work-item')
        $record = [pscustomobject]@{ Id = $id; Phase = $phase; Feature = $feature; State = $state;
                                    Dependencies = $dependencies; TaskIds = @(); DraftDocuments = @() }
        $workItems[$id] = $record
        $features[$feature] = $record
    }
    if (-not $headerSeen -or -not $separatorSeen) { $errors.Add('Execution index requires its five-column header and separator.') }
    if ($workItems.Count -eq 0) { $errors.Add('Execution index contains no work items.') }

    $stateByMark = @{ ' ' = 'pending'; '~' = 'in_progress'; '!' = 'blocked'; 'v' = 'validated'; 'x' = 'complete' }
    foreach ($feature in $features.Keys) {
        $record = $features[$feature]
        $bundle = ".specify/specs/$feature"
        if ($record.Id -eq 'M0' -and $feature -eq '0000-project-foundation') {
            [void](Read-ProtocolFile "$bundle/README.md")
            continue # Documented pre-spec historical exception, not a general missing-ledger exemption.
        }
        foreach ($name in @('spec.md', 'plan.md')) {
            $document = Read-ProtocolFile "$bundle/$name"
            $documentStatuses = @(Read-ProtocolStatus $document "$bundle/$name")
            if (@($documentStatuses | Where-Object { $_ -cmatch '^DRAFT\b' }).Count -gt 0) { $record.DraftDocuments += "$bundle/$name" }
        }
        if ($feature -ne '0001-platform-layer') { [void](Read-ProtocolFile "$bundle/research.md") }
        $ledger = Read-ProtocolFile "$bundle/tasks.md"
        try { $hostMaps[$feature] = Get-TaskHostMap $ledger $feature }
        catch { $errors.Add($_.Exception.Message); $hostMaps[$feature] = @{} }
        $ledgerStatuses = @(Read-ProtocolStatus $ledger "$bundle/tasks.md")
        if (@($ledgerStatuses | Where-Object { $_ -cmatch '^DRAFT\b' }).Count -gt 0) { $record.DraftDocuments += "$bundle/tasks.md" }
        $featureId = $feature.Substring(0, 4)
        if ([int]$featureId -ge 40) {
            # ADR-0039 Decision 4: concise evidence in ledgers of feature 0040 onward.
            $lineNumber = 0
            foreach ($ledgerLine in ($ledger -split '\r?\n')) {
                $lineNumber++
                if ($ledgerLine.Length -gt 800) { $errors.Add("Line over 800 characters in $bundle/tasks.md:$lineNumber ($($ledgerLine.Length)); keep evidence short and move detail to the PR") }
            }
            # A completed task's record carries at most one PR line, never a pending one.
            foreach ($block in [regex]::Matches($ledger, '(?ms)^- \[x\] (?<id>T[0-9]{3,}[a-z]?)\b.*?(?=^- \[|^#|\z)')) {
                $prLines = @([regex]::Matches($block.Value, '(?m)^[ \t]+PR:[^\r\n]*') | ForEach-Object { $_.Value.Trim() })
                if ($prLines.Count -gt 1 -or @($prLines | Where-Object { $_ -cmatch '^PR:\s*pending' }).Count -gt 0) {
                    $errors.Add("Completed task $($block.Groups['id'].Value) in $bundle/tasks.md has a pending or duplicate PR line ($($prLines.Count) found)")
                }
            }
        }
        $candidates = [System.Collections.Generic.List[object]]::new()
        foreach ($lineMatch in [regex]::Matches($ledger, '(?m)^[^\r\n]+')) {
            $line = $lineMatch.Value
            $candidate = $line -match '^[ \t]*(?:[-+*]|[0-9]+[.)])[ \t]*(?:\[|(?:[0-9]{4}:)?[Tt][0-9])' -or
                $line -match '^[ \t]*\[[^\]\r\n]*\][ \t]*(?:[0-9]{4}:)?[Tt]' -or
                $line -match '^[ \t]*(?:[0-9]{4}:)?[Tt][0-9]+[a-z]?[ \t]+[—–-](?:[ \t]|$)'
            if (-not $candidate) { continue }
            $headerMatch = [regex]::Match($line, '^- \[(?<mark>[ x~!v])\] (?<id>T[0-9]{3,}[a-z]?)[ \t]+\S.*$')
            if (-not $headerMatch.Success) { $errors.Add("Malformed task candidate in $bundle/tasks.md: $line") }
            $candidates.Add([pscustomobject]@{ Index = $lineMatch.Index; Header = $headerMatch })
        }
        $orderedIds = [System.Collections.Generic.List[string]]::new()
        for ($i = 0; $i -lt $candidates.Count; $i++) {
            $candidate = $candidates[$i]
            $match = $candidate.Header
            if (-not $match.Success) { continue }
            $localId = $match.Groups['id'].Value
            $id = "${featureId}:$localId"
            if ($tasks.ContainsKey($id)) { $errors.Add("Duplicate task ID: $id"); continue }
            $end = $ledger.Length
            if ($i + 1 -lt $candidates.Count) { $end = $candidates[$i + 1].Index }
            $body = $ledger.Substring($candidate.Index, $end - $candidate.Index)
            $dependencyFields = [regex]::Matches($body, '(?im)^[ \t]*(?:[-+*][ \t]+)?(?:Depends[ \t]+on|Prerequisites)\b[^\r\n]*')
            $dependencies = @()
            $dependsCount = 0
            foreach ($field in $dependencyFields) {
                if ($field.Value -match '\bPrerequisites\b') {
                    $errors.Add("Unsupported Prerequisites task field in $id; use Depends on with task IDs and record approval prose separately.")
                    continue
                }
                $dependsCount++
                $dependencyMatch = [regex]::Match($field.Value, '^[ \t]+Depends on:[ \t]*(?<value>[^\r\n]*)$')
                if (-not $dependencyMatch.Success) { $errors.Add("Malformed Depends on field in $id`: $($field.Value)"); continue }
                $dependencies += @(Read-Dependencies ($dependencyMatch.Groups['value'].Value.Trim()) $id 'Task' $featureId)
            }
            if ($dependsCount -gt 1) { $errors.Add("Duplicate Depends on fields in $id") }
            $tasks[$id] = [pscustomobject]@{ Id = $id; Feature = $feature; Mark = $match.Groups['mark'].Value
                State = $stateByMark[$match.Groups['mark'].Value]; Dependencies = $dependencies; Body = $body }
            $orderedIds.Add($id)
        }
        $firstTaskOffset = if ($candidates.Count -gt 0) { $candidates[0].Index } else { $ledger.Length }
        if ($ledger.Substring(0, $firstTaskOffset) -match '(?im)^[ \t]*(?:[-+*][ \t]+)?(?:Depends[ \t]+on|Prerequisites)\b') {
            $errors.Add("Orphan dependency field before any task in $bundle/tasks.md")
        }
        $record.TaskIds = @($orderedIds.ToArray())
        if ($orderedIds.Count -eq 0) { $errors.Add("Empty task ledger: $bundle/tasks.md") }
        $incomplete = @($record.TaskIds | Where-Object { $tasks[$_].State -ne 'complete' })
        if ($record.State -eq 'COMPLETE' -and $incomplete.Count -gt 0) {
            $errors.Add("$($record.Id) is COMPLETE with incomplete tasks: $($incomplete -join ', ')")
        }
        foreach ($header in $ledgerStatuses) {
            if ($header -cmatch '(?:^|;[ \t]*)(?:DONE|COMPLETE)\b' -and $incomplete.Count -gt 0) {
                $errors.Add("Ledger completion header contradicts task states: $bundle/tasks.md")
            }
        }
    }

    foreach ($record in $workItems.Values) {
        foreach ($dependency in $record.Dependencies) {
            if (-not $workItems.ContainsKey($dependency)) { $errors.Add("Unknown work-item dependency in $($record.Id): $dependency") }
            elseif ($record.State -eq 'COMPLETE' -and $workItems[$dependency].State -ne 'COMPLETE') {
                $errors.Add("$($record.Id) is COMPLETE before dependency $dependency")
            }
        }
    }
    foreach ($task in $tasks.Values) {
        foreach ($dependency in $task.Dependencies) {
            if (-not $tasks.ContainsKey($dependency)) { $errors.Add("Unknown task dependency in $($task.Id): $dependency") }
            elseif ($task.State -eq 'complete' -and $tasks[$dependency].State -ne 'complete') {
                $errors.Add("$($task.Id) is complete before dependency $dependency")
            }
        }
    }
    Check-Cycles $workItems 'Work-item'
    Check-Cycles $tasks 'Task'

    foreach ($key in @('Milestone', 'Feature', 'Task', 'Phase', 'Branch', 'Integration base', 'Checkpoint', 'Blocked by', 'Resume')) {
        $values = [regex]::Matches($status, '(?m)^- ' + [regex]::Escape($key) + ':[ \t]*([^\r\n]*)')
        if ($values.Count -ne 1) { $errors.Add("PROJECT_STATUS requires exactly one '$key' field."); continue }
        $checkpoint[$key] = $values[0].Groups[1].Value.Trim()
        if ($checkpoint[$key].Length -eq 0) { $errors.Add("PROJECT_STATUS field '$key' must not be empty.") }
    }
    if ($checkpoint.ContainsKey('Milestone') -and $checkpoint.ContainsKey('Feature')) {
        $workItem = $checkpoint['Milestone']
        $feature = $checkpoint['Feature']
        if (-not $workItems.ContainsKey($workItem)) { $errors.Add("Unknown checkpoint work item: $workItem") }
        elseif ($workItems[$workItem].Feature -ne $feature) { $errors.Add('Checkpoint milestone/feature mapping disagrees with execution index.') }
        else {
            if ($workItems[$workItem].State -in @('DRAFT', 'BLOCKED')) {
                $blockers.Add("Selected work item $workItem is $($workItems[$workItem].State)")
            }
            foreach ($document in $workItems[$workItem].DraftDocuments) {
                $blockers.Add("Selected feature has DRAFT status in $document; explicit approval is required")
            }
            foreach ($dependency in $workItems[$workItem].Dependencies) {
                if ($workItems.ContainsKey($dependency) -and $workItems[$dependency].State -ne 'COMPLETE') {
                    $blockers.Add("Work-item dependency $dependency is $($workItems[$dependency].State)")
                }
            }
        }
    }
    $allowedPhases = @('selection', 'implementation', 'validation', 'publication', 'awaiting_approval', 'awaiting_verification', 'blocked', 'idle')
    if ($checkpoint.ContainsKey('Phase') -and $checkpoint['Phase'] -cnotin $allowedPhases) {
        $errors.Add("Invalid checkpoint phase: $($checkpoint['Phase'])")
    }
    $idleWithoutTask = $checkpoint.ContainsKey('Phase') -and $checkpoint['Phase'] -ceq 'idle' -and
        $checkpoint.ContainsKey('Task') -and $checkpoint['Task'] -ceq 'none'
    foreach ($key in @('Branch', 'Integration base', 'Checkpoint')) {
        if (-not $checkpoint.ContainsKey($key)) { continue }
        $value = $checkpoint[$key]
        if ($value -ceq 'none') {
            if ($key -ne 'Checkpoint' -and -not $idleWithoutTask) { $errors.Add("$key may be none only in an idle checkpoint with no task.") }
        }
        elseif ($key -eq 'Branch') {
            if (-not (Test-ProtocolRef $value)) { $errors.Add("Invalid checkpoint Branch: $value") }
        }
        elseif (-not (Test-Commitish $value)) { $errors.Add("Invalid checkpoint $key`: $value") }
    }
    if ($checkpoint.ContainsKey('Phase') -and $checkpoint['Phase'] -in @('selection', 'idle')) {
        $blockers.Add("Execution phase is $($checkpoint['Phase']); no execution is ready")
    }
    if ($checkpoint.ContainsKey('Task') -and $checkpoint['Task'] -cne 'none') {
        $selectedTask = $checkpoint['Task']
        if ($selectedTask -cnotmatch '^[0-9]{4}:T[0-9]{3,}[a-z]?$') { $errors.Add("Invalid selected task ID: $selectedTask") }
        if (-not $tasks.ContainsKey($selectedTask)) { $errors.Add("Unknown selected task: $selectedTask") }
        else {
            $selected = $tasks[$selectedTask]
            if ($checkpoint.ContainsKey('Feature') -and $selected.Feature -ne $checkpoint['Feature']) {
                $errors.Add('Selected task belongs to a different feature.')
            }
            $map = $hostMaps[$selected.Feature]
            $ids = $features[$selected.Feature].TaskIds
            if ($map.Count) {
                $executionHost = Get-RecordedHost $status
                $requiredHost = $map[$selectedTask].Required
                $completed = @{}
                foreach ($item in $tasks.Values) { if ($item.Mark -eq 'x') { $completed[$item.Id] = $true } }
                $choice = Resolve-HostTask $tasks[$ids] $map $completed $executionHost $selectedTask
                foreach ($id in $ids) {
                    if ($tasks[$id].Mark -eq '~' -and $id -ne $selectedTask -and $tasks[$id].Body -notmatch '(?m)^  Weight: light\s*$') {
                        $errors.Add("Unresolved active task $id outside the checkpoint")
                    }
                }
                if ($choice.Id -cne $selectedTask) { $errors.Add("Unexpected selection $selectedTask on $executionHost, expected $($choice.Id)") }
                if ($requiredHost -notin 'any',$executionHost) { $errors.Add("$selectedTask requires $requiredHost") }
                if ($choice.Reason) { $blockers.Add("$($choice.Id) $($choice.Reason)") }
            }
            else {
                foreach ($id in $ids) {
                    if ($id -eq $selectedTask) { break }
                    if ($tasks[$id].State -ne 'complete') { $errors.Add("Selected task skips incomplete earlier tasks: $id") }
                }
            }
            foreach ($dependency in $selected.Dependencies) {
                if ($tasks.ContainsKey($dependency) -and $tasks[$dependency].State -ne 'complete') { $blockers.Add("Task dependency $dependency is incomplete") }
            }
            if ($selected.State -eq 'blocked') { $blockers.Add("$selectedTask is blocked in its ledger") }
            if ($selected.State -eq 'complete' -and $checkpoint.ContainsKey('Phase') -and $checkpoint['Phase'] -ne 'publication') {
                $errors.Add('Completed selected task needs a publication recovery checkpoint or must be cleared.')
            }
        }
    }
    elseif ($checkpoint.ContainsKey('Phase') -and $checkpoint['Phase'] -notin @('selection', 'idle')) {
        $errors.Add('An active execution phase requires a selected task.')
    }
    if ($checkpoint.ContainsKey('Blocked by') -and $checkpoint['Blocked by'] -ne 'none') { $blockers.Add($checkpoint['Blocked by']) }
    if ($checkpoint.ContainsKey('Phase') -and $checkpoint['Phase'] -in @('awaiting_approval', 'awaiting_verification', 'blocked')) {
        if (-not $checkpoint.ContainsKey('Blocked by') -or $checkpoint['Blocked by'] -eq 'none') { $errors.Add('A blocked/waiting phase requires an explicit unblock condition.') }
        $blockers.Add("Execution phase is $($checkpoint['Phase'])")
    }

    if ($CheckTracked) {
        $tracked = @(& git -C $Root ls-files --)
        if ($LASTEXITCODE -ne 0) { $errors.Add('Cannot inspect Git-tracked protocol files.') }
        else {
            $trackedSet = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
            foreach ($path in $tracked) { [void]$trackedSet.Add($path.Replace('\', '/')) }
            foreach ($path in $requiredFiles) {
                if (-not $trackedSet.Contains($path)) { $errors.Add("Protocol context is not Git-tracked: $path") }
            }
        }
    }
}
catch {
    $errors.Add("State check could not complete: $($_.Exception.Message)")
}

$consistent = $errors.Count -eq 0
$ready = $consistent -and $blockers.Count -eq 0
$result = [pscustomobject]@{ consistent = $consistent; ready = $ready; selectedTask = $selectedTask;
    executionHost = $executionHost; requiredHost = $requiredHost;
    workItems = $workItems.Count; tasks = $tasks.Count; blockers = @($blockers.ToArray()); errors = @($errors.ToArray()) }
if ($Json) { $result | ConvertTo-Json -Depth 5 }
else {
    $label = if ($consistent) { 'PASS' } else { 'FAIL' }
    Write-Output "State consistency: $label; ready: $ready; selected: $selectedTask; tasks: $($tasks.Count)"
    foreach ($errorMessage in $errors) { Write-Output "ERROR: $errorMessage" }
    foreach ($blocker in $blockers) { Write-Output "BLOCKED: $blocker" }
}
if (-not $consistent -or ($RequireReady -and -not $ready)) { exit 1 }
exit 0
