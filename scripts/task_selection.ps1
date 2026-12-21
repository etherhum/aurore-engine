#Requires -Version 7.2
# ADR-0048. Pure ledger functions shared by generation, preview and verification.
# A missing field is allowed only for a wholly historical, untagged ledger.
function Get-TaskHostMap([string]$Text, [string]$Feature) {
    $pattern = '(?im)^[ \t]*(?:[-+*][ \t]+)?Host[ \t]*:[^\r\n]*'
    $fields = [regex]::Matches($Text, $pattern)
    if (!$fields.Count -and $Feature -ne '0047-cross-platform') { return @{} }
    $map = @{}
    $prefix = $Feature.Substring(0, 4)
    foreach ($block in [regex]::Matches($Text, '(?ms)^- \[[ x~!v]\] (?<id>T[0-9]{3,}[a-z]?)\b.*?(?=^- \[|\z)')) {
        $id = "${prefix}:$($block.Groups['id'].Value)"
        $tags = [regex]::Matches($block.Value, $pattern)
        if ($tags.Count -ne 1 -or $tags[0].Value -cnotmatch '^[ \t]+Host:[ \t]+(any|windows|mac)[ \t]*$') {
            throw "$id requires exactly one Host field (any, windows or mac)"
        }
        $required = $Matches[1]
        $deps = [regex]::Matches($block.Value, '(?m)^[ \t]+Depends on:[ \t]*([^\r\n]*)')
        if ($deps.Count -ne 1) { throw "$id requires exactly one Depends on field" }
        $dependencies = @()
        $value = $deps[0].Groups[1].Value.Trim()
        if ($value -cne 'none') {
            foreach ($entry in $value.Split(',')) {
                $dep = $entry.Trim()
                if ($dep -cmatch '^T[0-9]{3,}[a-z]?$') { $dep = "${prefix}:$dep" }
                if ($dep -cnotmatch '^\d{4}:T[0-9]{3,}[a-z]?$' -or $dep -in $dependencies) { throw "Invalid dependency $dep in $id" }
                # Tagged ledgers are topologically ordered, including convergence.
                if ($dep.StartsWith("${prefix}:") -and !$map.ContainsKey($dep)) { throw "$id has unknown or out-of-order dependency $dep" }
                $dependencies += $dep
            }
        }
        $map.Add($id, [pscustomobject]@{
            Required = $required
            Dependencies = $dependencies
            Approval = $block.Value -match '(?im)^[ \t]+Approval:[ \t]+pending\b'
        })
    }
    if ($map.Count -ne $fields.Count) { throw "Orphan Host field in $Feature" }
    return $map
}

function Get-RecordedHost([string]$Status) {
    $lines = [regex]::Matches($Status, '(?m)^- Execution host: ([^\r\n]*)')
    if (!$lines.Count) { return '' }
    if ($lines.Count -ne 1 -or $lines[0].Groups[1].Value -cnotin 'windows','mac') {
        throw 'Invalid or duplicate execution host'
    }
    return $lines[0].Groups[1].Value
}

function Resolve-HostTask($Tasks, $Map, $Completed, [string]$ExecutionHost, [string]$Replay = '') {
    if ($ExecutionHost -cnotin 'windows','mac') { throw "Unknown execution host '$ExecutionHost' (expected windows or mac)" }
    # A completed prerequisite must itself have a complete chain. The verifier
    # also checks cross-ledger edges and cycles before allowing execution.
    foreach ($task in $Tasks) {
        if ($task.Mark -ne 'x') { continue }
        foreach ($dep in $Map[$task.Id].Dependencies) {
            if (!$Completed.ContainsKey($dep)) { throw "$($task.Id) is complete before dependency $dep" }
        }
    }
    $first = $null
    foreach ($task in $Tasks) {
        if ($task.Mark -eq 'x' -and $task.Id -ne $Replay) { continue }
        $rule = $Map[$task.Id]
        if (!$first) { $first = $task }
        $compatible = $rule.Required -in 'any',$ExecutionHost
        if (!$compatible -and $task.Mark -eq ' ' -and !$rule.Approval) { continue }
        $reason = $null
        if (!$compatible) { $reason = "requires $($rule.Required)" }
        elseif ($task.Mark -eq '!') { $reason = 'blocked' }
        elseif ($rule.Approval) { $reason = 'awaiting approval' }
        else {
            foreach ($dep in $rule.Dependencies) {
                if (!$Completed.ContainsKey($dep)) {
                    $reason = "requires $dep"
                    if ($Map.ContainsKey($dep)) { $reason += " [Host: $($Map[$dep].Required)]" }
                    break
                }
            }
        }
        return [pscustomobject]@{ Id = $task.Id; Required = $rule.Required; Reason = $reason }
    }
    if ($first) {
        $required = $Map[$first.Id].Required
        return [pscustomobject]@{ Id = $first.Id; Required = $required; Reason = "requires $required" }
    }
}
