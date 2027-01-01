[CmdletBinding()]
param(
    [string]$ProjectRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$ReportPath = (Join-Path $env:TEMP "MAD-BOY-FL-Studio-Preflight.json"),
    [switch]$LaunchHost
)

$ErrorActionPreference = "Stop"
$minimumVersion = [version]"20.7.2"
$checks = [ordered]@{}
$notes = [System.Collections.Generic.List[string]]::new()

function Find-FlStudioExecutable {
    $candidates = [System.Collections.Generic.List[string]]::new()
    $programFiles = @($env:ProgramFiles, [Environment]::GetEnvironmentVariable("ProgramFiles(x86)"))
    foreach ($base in $programFiles) {
        if (-not $base) { continue }
        $imageLine = Join-Path $base "Image-Line"
        if (Test-Path $imageLine) {
            Get-ChildItem -Path $imageLine -Directory -Filter "FL Studio*" -ErrorAction SilentlyContinue |
                ForEach-Object {
                    foreach ($name in @("FL64.exe", "FL.exe")) {
                        $candidate = Join-Path $_.FullName $name
                        if (Test-Path $candidate) { $candidates.Add($candidate) }
                    }
                }
        }
    }

    $uninstallRoots = @(
        "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall",
        "HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall",
        "HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall"
    )
    foreach ($root in $uninstallRoots) {
        if (-not (Test-Path $root)) { continue }
        Get-ChildItem $root -ErrorAction SilentlyContinue | ForEach-Object {
            $entry = Get-ItemProperty $_.PSPath -ErrorAction SilentlyContinue
            if ($entry.DisplayName -like "FL Studio*" -and $entry.InstallLocation) {
                foreach ($name in @("FL64.exe", "FL.exe")) {
                    $candidate = Join-Path $entry.InstallLocation $name
                    if (Test-Path $candidate) { $candidates.Add($candidate) }
                }
            }
        }
    }
    return ($candidates | Select-Object -Unique | Select-Object -First 1)
}

$hostExe = Find-FlStudioExecutable
if ($hostExe) {
    $hostVersionText = (Get-Item $hostExe).VersionInfo.ProductVersion
    $hostVersion = $null
    if ([version]::TryParse(($hostVersionText -replace '[^0-9\.].*$', ''), [ref]$hostVersion)) {
        $checks.FLStudio = [ordered]@{
            executable = $hostExe
            version = $hostVersion.ToString()
            meetsMinimum = ($hostVersion -ge $minimumVersion)
        }
    } else {
        $checks.FLStudio = [ordered]@{
            executable = $hostExe
            version = $hostVersionText
            meetsMinimum = $false
            note = "Could not parse the installed host version."
        }
    }
} else {
    $checks.FLStudio = [ordered]@{ found = $false; meetsMinimum = $false }
    $notes.Add("FL Studio executable was not found in standard Image-Line install locations.")
}

$vst3Root = Join-Path $env:CommonProgramFiles "VST3"
$vst3Bundle = $null
if (Test-Path $vst3Root) {
    $vst3Bundle = Get-ChildItem -Path $vst3Root -Directory -Filter "*.vst3" -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match "Mad.?Boy|MAD BOY" } |
        Select-Object -First 1
}
$checks.VST3 = [ordered]@{
    bundleFound = ($null -ne $vst3Bundle)
    path = if ($vst3Bundle) { $vst3Bundle.FullName } else { $null }
}

$sourceScript = Join-Path $ProjectRoot "FLStudio\MAD_BOY_PRAKASH\device_MadBoyPrakash.py"
$scriptInstalled = $false
$scriptDestination = $null
$installMessage = "Source controller script not found."
if (Test-Path $sourceScript) {
    $hardwareRoot = Join-Path ([Environment]::GetFolderPath("MyDocuments")) "Image-Line\FL Studio\Settings\Hardware"
    $deviceFolder = Join-Path $hardwareRoot "MAD BOY PRAKASH"
    $scriptDestination = Join-Path $deviceFolder "device_MadBoyPrakash.py"
    New-Item -ItemType Directory -Path $deviceFolder -Force | Out-Null

    if (Test-Path $scriptDestination) {
        $sourceHash = (Get-FileHash $sourceScript -Algorithm SHA256).Hash
        $installedHash = (Get-FileHash $scriptDestination -Algorithm SHA256).Hash
        if ($sourceHash -eq $installedHash) {
            $scriptInstalled = $true
            $installMessage = "Already installed; identical SHA-256. No file changed."
        } else {
            $installMessage = "An existing different controller script was preserved; no overwrite performed."
            $notes.Add($installMessage)
        }
    } else {
        Copy-Item -LiteralPath $sourceScript -Destination $scriptDestination
        $scriptInstalled = $true
        $installMessage = "Installed controller script without overwriting an existing file."
    }
}
$checks.ControllerScript = [ordered]@{
    installedOrCurrent = $scriptInstalled
    path = $scriptDestination
    result = $installMessage
}

$checks.NativePatcherGraph = [ordered]@{
    generated = $false
    verifiedInHost = $false
    status = "NOT_AUTOMATED"
    reason = "The public FL Studio MIDI scripting API does not expose Patcher Map module/cable creation. No binary .fst structure is guessed or fabricated."
}
$checks.HostAcceptance = [ordered]@{
    pluginScan = "NOT_PERFORMED"
    midiRouting = "NOT_PERFORMED"
    patcherEventAndAudioLinks = "NOT_PERFORMED"
    projectSaveReopen = "NOT_PERFORMED"
    soundLibrary = "NOT_PERFORMED"
    standaloneAudioDevice = "NOT_PERFORMED"
}
$checks.Overall = if ($checks.FLStudio.meetsMinimum -and $checks.VST3.bundleFound -and $scriptInstalled) {
    "PREFLIGHT_READY_HOST_ACCEPTANCE_STILL_REQUIRED"
} else {
    "PREFLIGHT_INCOMPLETE"
}

$report = [ordered]@{
    generatedAtUtc = [DateTime]::UtcNow.ToString("o")
    minimumFLStudioVersion = $minimumVersion.ToString()
    projectRoot = (Resolve-Path $ProjectRoot).Path
    checks = $checks
    notes = @($notes)
}
$reportDirectory = Split-Path -Parent $ReportPath
if ($reportDirectory -and -not (Test-Path $reportDirectory)) {
    New-Item -ItemType Directory -Path $reportDirectory -Force | Out-Null
}
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportPath -Encoding UTF8

Write-Host "MAD BOY PRAKASH - FL Studio preflight: $($checks.Overall)"
Write-Host "Report: $ReportPath"
Write-Host "Native Patcher graph: NOT AUTOMATED (no supported public graph-editing API)"
Write-Host "Host acceptance: NOT PERFORMED by this preflight."

if ($LaunchHost) {
    if (-not $hostExe) { throw "Cannot launch FL Studio: executable was not found." }
    if (-not $checks.FLStudio.meetsMinimum) {
        throw "Installed FL Studio does not meet the minimum version $minimumVersion."
    }
    Start-Process -FilePath $hostExe
}
