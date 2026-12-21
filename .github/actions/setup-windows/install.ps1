#Requires -Version 7.2
<#
.SYNOPSIS
    Installs the pinned CI tools missing from the GitHub-hosted Windows image (ADR-0050).
.DESCRIPTION
    Every download is checked against a SHA-256 recorded here before it is used. Visual
    Studio, CMake, Ninja and Git come from the runner image and are only checked, later,
    by scripts/verify_environment.ps1. To change a version, change its URL and hash together.
#>
[CmdletBinding()]
param([ValidateSet('format', 'build')][string]$Tools = 'build')

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$llvmVersion = '22.1.8'
$sdkVersion = '1.4.357.0'
$sccacheVersion = '0.20.1'
$vcpkgCommit = 'b81cab76a175645e047601da8f982ad86bff1cc3'

# RUNNER_TEMP is on the fast work drive (D:); the tool cache is on the slower system drive.
$downloads = Join-Path $env:RUNNER_TEMP 'aurore-downloads'
$toolRoot = Join-Path $env:RUNNER_TEMP 'aurore-tools'
New-Item -ItemType Directory -Force -Path $downloads, $toolRoot | Out-Null

$jobs = @(
    @{ Name = 'llvm'; Url = "https://github.com/llvm/llvm-project/releases/download/llvmorg-$llvmVersion/LLVM-$llvmVersion-win64.exe"
       Sha = '16e5709785fef73c854646241c4a92c5cd574318d1b33c63330dd7721903e55c' }
)
if ($Tools -eq 'build') {
    $jobs += @{ Name = 'vulkan-sdk'; Url = "https://sdk.lunarg.com/sdk/download/$sdkVersion/windows/vulkansdk-windows-X64-$sdkVersion.exe"
                Sha = '81f474711e9042f4cd22b31b2f7a8870db2e428b21586fb43dd80150be97310d' }
    $jobs += @{ Name = 'sccache'; Url = "https://github.com/mozilla/sccache/releases/download/v$sccacheVersion/sccache-v$sccacheVersion-x86_64-pc-windows-msvc.zip"
                Sha = 'ca500a01139e9af8d5f5a5e69b6a0dd941ed79ed3399a91cc35bba484fe732fa' }
    $jobs += @{ Name = 'vcpkg' }
}

$results = $jobs | ForEach-Object -ThrottleLimit 4 -Parallel {
    $ErrorActionPreference = 'Stop'
    $PSNativeCommandUseErrorActionPreference = $false
    $job = $_
    $clock = [Diagnostics.Stopwatch]::StartNew()
    try {
        $target = Join-Path $using:toolRoot $job.Name
        if ($job.Url) {
            $file = Join-Path $using:downloads ([IO.Path]::GetFileName($job.Url))
            curl.exe --fail --silent --show-error --location --retry 5 --retry-all-errors --output $file $job.Url
            if ($LASTEXITCODE -ne 0) { throw "download failed: $LASTEXITCODE" }
            $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -cne $job.Sha) { throw "SHA-256 mismatch: expected $($job.Sha), got $actual" }
        }
        switch ($job.Name) {
            'vulkan-sdk' {
                # A full install, not copy_only: the Vulkan loader goes to System32.
                $process = Start-Process -FilePath $file -Wait -PassThru -ArgumentList @(
                    '--root', $target, '--accept-licenses', '--default-answer', '--confirm-command', 'install')
                if ($process.ExitCode -ne 0) { throw "installer failed: $($process.ExitCode)" }
            }
            'vcpkg' {
                # Depth 1 is enough: the manifest baseline is this same commit.
                git init --quiet $target
                git -C $target fetch --quiet --depth 1 https://github.com/microsoft/vcpkg.git $using:vcpkgCommit
                if ($LASTEXITCODE -ne 0) { throw "fetch failed: $LASTEXITCODE" }
                git -C $target -c advice.detachedHead=false checkout --quiet FETCH_HEAD
                if ($LASTEXITCODE -ne 0) { throw "checkout failed: $LASTEXITCODE" }
                & (Join-Path $target 'bootstrap-vcpkg.bat') -disableMetrics | Out-Null
                if ($LASTEXITCODE -ne 0) { throw "bootstrap failed: $LASTEXITCODE" }
            }
            default {
                7z x $file "-o$target" -y -bso0 -bsp0
                if ($LASTEXITCODE -ne 0) { throw "extraction failed: $LASTEXITCODE" }
            }
        }
        if ($job.Url) { Remove-Item -LiteralPath $file }
        [pscustomobject]@{ Name = $job.Name; Error = $null; Seconds = [int]$clock.Elapsed.TotalSeconds }
    } catch {
        [pscustomobject]@{ Name = $job.Name; Error = "$_"; Seconds = [int]$clock.Elapsed.TotalSeconds }
    }
}
$results | ForEach-Object { Write-Host "$($_.Name): $(if ($_.Error) { "FAILED: $($_.Error)" } else { 'ok' }) ($($_.Seconds) s)" }
if (@($results | Where-Object Error).Count -gt 0) { throw 'Toolchain setup failed.' }

function Add-JobPath([string]$Directory) {
    if (-not (Test-Path -LiteralPath $Directory -PathType Container)) { throw "Missing tool directory: $Directory" }
    $Directory | Out-File -FilePath $env:GITHUB_PATH -Append -Encoding utf8
}
function Add-JobVariable([string]$Name, [string]$Value) {
    "$Name=$Value" | Out-File -FilePath $env:GITHUB_ENV -Append -Encoding utf8
    Write-Host "$Name=$Value"
}

# Later entries come first in PATH, so this LLVM precedes the older one in the image.
Add-JobPath (Join-Path $toolRoot 'llvm/bin')
if ($Tools -eq 'build') {
    Add-JobPath (Join-Path $toolRoot "sccache/sccache-v$sccacheVersion-x86_64-pc-windows-msvc")
    $sdk = Join-Path $toolRoot 'vulkan-sdk'
    Add-JobPath (Join-Path $sdk 'Bin')
    Add-JobVariable 'VULKAN_SDK' $sdk
    Add-JobVariable 'VCPKG_ROOT' (Join-Path $toolRoot 'vcpkg')
    # The two directories the workflow restores and saves with actions/cache.
    $binaryCache = Join-Path $env:RUNNER_TEMP 'aurore-vcpkg-binary'
    New-Item -ItemType Directory -Force -Path $binaryCache | Out-Null
    Add-JobVariable 'VCPKG_BINARY_SOURCES' "clear;files,$binaryCache,readwrite"
    Add-JobVariable 'SCCACHE_DIR' (Join-Path $env:RUNNER_TEMP 'aurore-sccache')
    Add-JobVariable 'SCCACHE_CACHE_SIZE' '2G'
    Add-JobVariable 'SCCACHE_IDLE_TIMEOUT' '0'
    Add-JobVariable 'CMAKE_BUILD_PARALLEL_LEVEL' "$([Environment]::ProcessorCount)"
    Add-JobVariable 'VCPKG_MAX_CONCURRENCY' "$([Environment]::ProcessorCount)"
}
