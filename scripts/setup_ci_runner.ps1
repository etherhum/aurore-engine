#Requires -Version 7.2
<#
.SYNOPSIS
    Installs only STATION-2 for etherhum/aurore-engine as NETWORK SERVICE.
.DESCRIPTION
    Run in a human-approved elevated Windows x64 PowerShell 7 shell with an
    authenticated GitHub maintainer account. No parameters, replacement,
    cleanup, toolchain installation, or interactive-runner fallback exists.
    A failed installation is retained for explicit human recovery.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
Set-StrictMode -Version Latest

$repository = 'etherhum/aurore-engine'
$runnerName = 'STATION-2'
$destination = 'C:\actions-runner-2'
$serviceName = 'actions.runner.etherhum-aurore-engine.STATION-2'
$originalServiceName = 'actions.runner.etherhum-aurore-engine.STATION'
$stage = 'read-only prerequisite checks'
$createdDestination = $false
$tokenEnvironmentSet = $false
$registration = $null
$configOutput = $null

function Invoke-GhJson([string[]]$Arguments) {
    # Capture, but never echo API bodies or native diagnostics: they can contain secrets.
    $response = @(& $script:ghPath api --hostname github.com -H 'Accept: application/vnd.github+json' @Arguments 2>&1)
    $status = $LASTEXITCODE
    if ($status -ne 0) { throw "GitHub API request failed (exit $status); check maintainer authentication/permissions separately." }
    try { return ($response -join "`n" | ConvertFrom-Json -ErrorAction Stop) }
    catch { throw 'GitHub API returned invalid JSON; response withheld.' }
}

function Get-RepositoryRunners {
    $pages = Invoke-GhJson -Arguments @("repos/$script:repository/actions/runners?per_page=100", '--paginate', '--slurp')
    return @($pages | ForEach-Object { $_.runners })
}

function Assert-NoSecondService {
    $services = @(Get-CimInstance Win32_Service)
    if (@($services | Where-Object {
        $_.Name -ieq $script:serviceName -or $_.PathName -match '(?i)C:\\actions-runner-2(?:\\|["\s]|$)'
    }).Count -ne 0) {
        throw 'A service already owns the second runner name or directory; refusing replacement.'
    }
}

try {
    if (-not $IsWindows -or [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'X64' -or
        -not [Environment]::Is64BitProcess) {
        throw 'This installer requires Windows x64 and a 64-bit PowerShell process.'
    }
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Administrator elevation is required. No files, tokens, registration or services were created.'
    }
    if (@(Get-ChildItem Env: | Where-Object { $_.Name -like 'ACTIONS_RUNNER_INPUT_*' }).Count -ne 0) {
        throw 'Clear preexisting ACTIONS_RUNNER_INPUT_* variables; configuration overrides are not allowed.'
    }
    $gh = Get-Command gh -CommandType Application -ErrorAction Stop | Select-Object -First 1
    $ghPath = $gh.Source
    $authOutput = @(& $ghPath auth status --hostname github.com 2>&1)
    if ($LASTEXITCODE -ne 0) { throw 'Authenticate the maintainer with gh auth login --hostname github.com in this elevated account first.' }
    $authOutput = $null
    $repo = Invoke-GhJson -Arguments @("repos/$repository")
    if ($repo.full_name -ine $repository -or -not $repo.private -or -not $repo.permissions.admin) {
        throw 'The authenticated account must administer the expected private repository.'
    }
    if (Test-Path -LiteralPath $destination) {
        throw 'C:\actions-runner-2 already exists (including empty/unowned directories); refusing reuse.'
    }
    $root = Get-Item -LiteralPath 'C:\' -Force
    if ($root.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'The destination parent must not be a reparse point.' }
    Assert-NoSecondService
    $original = Get-CimInstance Win32_Service -Filter "Name='$originalServiceName'"
    if (-not $original -or $original.PathName -notmatch '(?i)^"?C:\\actions-runner\\bin\\RunnerService\.exe"?(?:\s|$)' -or
        ($original.StartName -replace ' ', '') -ine 'NTAUTHORITY\NETWORKSERVICE') {
        throw 'Expected STATION service at C:\actions-runner under NETWORK SERVICE was not found; no changes made.'
    }
    $runners = @(Get-RepositoryRunners)
    if (@($runners | Where-Object { $_.name -ieq $runnerName }).Count -ne 0) {
        throw 'STATION-2 is already registered; refusing replacement, including offline runners.'
    }
    if (@($runners | Where-Object { $_.name -ieq 'STATION' }).Count -ne 1) {
        throw 'Expected existing STATION registration was not found; no changes made.'
    }
    $applications = @(Invoke-GhJson -Arguments @("repos/$repository/actions/runners/downloads"))
    $packages = @($applications | Where-Object { $_.os -eq 'win' -and $_.architecture -eq 'x64' })
    if ($packages.Count -ne 1) { throw 'Expected exactly one official Windows x64 runner application.' }
    $package = $packages[0]
    if ($package.filename -notmatch '^actions-runner-win-x64-(\d+\.\d+\.\d+)\.zip$') {
        throw 'Unexpected official runner filename.'
    }
    $version = $Matches[1]
    if ($package.download_url -cne "https://github.com/actions/runner/releases/download/v$version/$($package.filename)" -or
        $package.sha256_checksum -notmatch '^[a-fA-F0-9]{64}$') {
        throw 'Runner metadata must supply an official actions/runner HTTPS release URL and SHA256.'
    }

    $stage = 'download and checksum verification'
    # New-Item without -Force refuses a destination created after the prerequisite check.
    New-Item -ItemType Directory -Path $destination -ErrorAction Stop | Out-Null
    $createdDestination = $true
    $archive = Join-Path $destination $package.filename
    Invoke-WebRequest -Uri $package.download_url -OutFile $archive -ErrorAction Stop
    $actualHash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
    if ($actualHash -ine $package.sha256_checksum) { throw 'Runner SHA256 mismatch; extraction and registration refused.' }
    Write-Host "Official runner $version SHA256 verified: $actualHash"
    $stage = 'package extraction'
    [IO.Compression.ZipFile]::ExtractToDirectory($archive, $destination)
    foreach ($relative in @('config.cmd', 'bin\Runner.Listener.exe', 'bin\RunnerService.exe')) {
        if (-not (Test-Path -LiteralPath (Join-Path $destination $relative) -PathType Leaf)) {
            throw 'The verified package is missing a required runner file.'
        }
    }

    $stage = 'fresh registration and service configuration'
    # Check again: Windows runner configuration would otherwise replace an existing service.
    Assert-NoSecondService
    if (@(Get-RepositoryRunners | Where-Object { $_.name -ieq $runnerName }).Count -ne 0) {
        throw 'STATION-2 appeared during installation; refusing configuration.'
    }
    $registration = Invoke-GhJson -Arguments @('--method', 'POST', "repos/$repository/actions/runners/registration-token")
    if ([string]::IsNullOrWhiteSpace($registration.token) -or
        [DateTimeOffset]::Parse($registration.expires_at) -le [DateTimeOffset]::UtcNow) {
        throw 'A fresh nonexpired registration token was not returned; response withheld.'
    }
    # Official CommandSettings consumes and masks this environment input. Never place
    # the token on the command line, print config output, or start our own transcript.
    try {
        $env:ACTIONS_RUNNER_INPUT_TOKEN = $registration.token
        $tokenEnvironmentSet = $true
        Push-Location -LiteralPath $destination
        try {
            $configOutput = @(& .\config.cmd --unattended --url "https://github.com/$repository" --name $runnerName --work _work --runasservice --windowslogonaccount 'NT AUTHORITY\NETWORK SERVICE' 2>&1)
            $configStatus = $LASTEXITCODE
        } finally { Pop-Location }
        if ($configStatus -ne 0) { throw "Official config.cmd failed (exit $configStatus); captured output withheld to protect credentials." }
    } finally {
        Remove-Item Env:ACTIONS_RUNNER_INPUT_TOKEN -ErrorAction SilentlyContinue
        $registration = $null
        $configOutput = $null
    }

    $stage = 'local service and registration inventory'
    $service = Get-CimInstance Win32_Service -Filter "Name='$serviceName'"
    if (-not $service -or $service.State -ne 'Running' -or $service.StartMode -ne 'Auto' -or
        ($service.StartName -replace ' ', '') -ine 'NTAUTHORITY\NETWORKSERVICE' -or
        $service.PathName -notmatch '(?i)^"?C:\\actions-runner-2\\bin\\RunnerService\.exe"?(?:\s|$)') {
        throw 'STATION-2 service did not satisfy the running/automatic/NETWORK SERVICE/separate-path contract.'
    }
    $settings = Get-Content -LiteralPath (Join-Path $destination '.runner') -Raw | ConvertFrom-Json
    if ($settings.agentName -cne $runnerName -or $settings.workFolder -cne '_work') {
        throw 'Runner configuration does not have the expected name and private _work directory.'
    }
    $registered = @(Get-RepositoryRunners | Where-Object { $_.name -ieq $runnerName })
    if ($registered.Count -ne 1) { throw 'Expected exactly one STATION-2 registration after configuration.' }
    Write-Host "Installed $runnerName (id $($registered[0].id), API status $($registered[0].status)) as $serviceName."
    Write-Host 'STATION was not modified. Confirm online status separately; installation is not evidence of overlapping CI jobs.'
    exit 0
} catch {
    # Print only our bounded message, not ErrorRecord invocation details/API bodies.
    Write-Host "FAILED during $stage`: $($_.Exception.Message)" -ForegroundColor Red
    if ($createdDestination) {
        Write-Host 'Partial installation retained at C:\actions-runner-2. Inspect only STATION-2 registration/service and masked official _diag logs before human-approved recovery. No automatic removal/reset was attempted.'
    }
    exit 1
} finally {
    if ($tokenEnvironmentSet) { Remove-Item Env:ACTIONS_RUNNER_INPUT_TOKEN -ErrorAction SilentlyContinue }
    $registration = $null
    $configOutput = $null
}
