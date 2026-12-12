#Requires -Version 7.2
<#
.SYNOPSIS
  Install (or remove) the Windows logon task that starts the daily full CI matrix.
.DESCRIPTION
  Registers the per-user scheduled task "Aurore full CI". At each logon, after a
  two-minute delay, it runs scripts/dispatch_full_ci.ps1, which dispatches the
  full matrix only when no recent full run covers main (ADR-0039 Decision 5).
  No administrator rights are needed. -Unregister removes the task.
.EXAMPLE
  pwsh -NoProfile -File scripts/register_full_ci_logon_task.ps1
.EXAMPLE
  pwsh -NoProfile -File scripts/register_full_ci_logon_task.ps1 -Unregister
#>
[CmdletBinding()]
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [string]$TaskName = 'Aurore full CI',
    [switch]$Unregister
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw 'The logon task is Windows-only.' }

if ($Unregister) {
    if (Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue) {
        Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
        Write-Output "Removed scheduled task '$TaskName'."
    } else { Write-Output "No scheduled task '$TaskName'." }
    exit 0
}

$pwsh = (Get-Command pwsh -CommandType Application | Select-Object -First 1).Source
$script = Join-Path $Root 'scripts/dispatch_full_ci.ps1'
$user = [System.Security.Principal.WindowsIdentity]::GetCurrent().Name
$action = New-ScheduledTaskAction -Execute $pwsh -Argument "-NoProfile -NonInteractive -WindowStyle Hidden -File `"$script`"" -WorkingDirectory $Root
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $user
$trigger.Delay = 'PT2M'
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Minutes 15)
$principal = New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings -Principal $principal `
    -Description 'Dispatches the Aurore full CI matrix at logon when main has no recent full run (ADR-0039).' -Force | Out-Null
Write-Output "Registered scheduled task '$TaskName' for $user (logon + 2 min): $script"
