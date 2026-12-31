[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $BuildDirectory,
    [Parameter(Mandatory = $true)]
    [string] $OutputDirectory
)
$ErrorActionPreference = "Stop"
$buildRoot = (Resolve-Path -LiteralPath $BuildDirectory).Path
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$outputRoot = (Resolve-Path -LiteralPath $OutputDirectory).Path

$vst3Candidates = @(
    Get-ChildItem -LiteralPath $buildRoot -Directory -Filter "*.vst3" -Recurse |
        Where-Object { $_.FullName -match '[\\/]MadBoyPrakash_artefacts[\\/]' }
)
if ($vst3Candidates.Count -ne 1) {
    throw "Expected exactly one MAD BOY VST3 bundle under MadBoyPrakash_artefacts; found $($vst3Candidates.Count)."
}
$vst3 = $vst3Candidates[0]

$standaloneCandidates = @(
    Get-ChildItem -LiteralPath $buildRoot -File -Filter "*.exe" -Recurse |
        Where-Object {
            $_.FullName -match '[\\/]MadBoyPrakash_artefacts[\\/]' -and
            $_.FullName -match '[\\/]Standalone[\\/]'
        }
)
if ($standaloneCandidates.Count -ne 1) {
    throw "Expected exactly one Standalone EXE under the JUCE Standalone artefacts; found $($standaloneCandidates.Count)."
}
$standalone = $standaloneCandidates[0]

$moduleInfo = Get-ChildItem -LiteralPath $vst3.FullName -File -Filter "moduleinfo.json" -Recurse |
    Select-Object -First 1
if (-not $moduleInfo) {
    throw "VST3 bundle is incomplete: Contents/Resources/moduleinfo.json was not found."
}
$pluginBinary = Get-ChildItem -LiteralPath $vst3.FullName -File -Filter "*.vst3" -Recurse |
    Where-Object { $_.FullName -match '[\\/]x86_64-win[\\/]' } |
    Select-Object -First 1
if (-not $pluginBinary) {
    throw "VST3 bundle is incomplete: the x86_64-win plug-in binary was not found."
}

$stage = Join-Path $outputRoot "stage"
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
$vst3Out = Join-Path $stage "VST3"
$standaloneOut = Join-Path $stage "Standalone"
New-Item -ItemType Directory -Force -Path $vst3Out, $standaloneOut | Out-Null
Copy-Item -LiteralPath $vst3.FullName -Destination (Join-Path $vst3Out $vst3.Name) -Recurse
Copy-Item -LiteralPath $standalone.FullName -Destination $standaloneOut

$installNotes = @'
MAD BOY PRAKASH ULTIMATE STUDIO — WINDOWS x64 TEST PACKAGE

This is a validation build, not a final release.

CONTENTS
- VST3/: the complete JUCE VST3 bundle, including module metadata and x86_64-win binary.
- Standalone/: the Windows standalone application.

INSTALL THE VST3
1. Close FL Studio.
2. Copy the complete .vst3 folder from VST3/ to a VST3 scan folder, commonly:
   C:\Program Files\Common Files\VST3
3. Open FL Studio Plugin Manager and run a full plugin scan.
4. Confirm MAD BOY PRAKASH - ULTIMATE STUDIO appears as a VST3 instrument.
5. Load it in a test project and verify MIDI/audio routing before using it in production.

RUN STANDALONE
- Run the EXE from Standalone/.
- Keep the VST3 folder intact; do not copy only the inner binary from Contents/.

TEST STATUS
- This ZIP is generated only after the Windows configure, build and automated test steps pass.
- A successful package check confirms bundle structure and file presence, not manual FL Studio compatibility.
- Preserve project data and backups when testing persistence or recovery features.
'@
Set-Content -LiteralPath (Join-Path $stage "INSTALL.txt") -Value $installNotes -Encoding UTF8

$hashVst3 = (Get-FileHash -LiteralPath $pluginBinary.FullName -Algorithm SHA256).Hash
$hashExe = (Get-FileHash -LiteralPath $standalone.FullName -Algorithm SHA256).Hash
$manifest = @(
    "Package: MAD BOY PRAKASH ULTIMATE STUDIO Windows x64 TEST",
    "Commit: $env:GITHUB_SHA",
    "Configuration: Release",
    "Architecture: x64",
    "VST3 bundle: $($vst3.Name)",
    "VST3 binary SHA256: $hashVst3",
    "Standalone EXE: $($standalone.Name)",
    "Standalone SHA256: $hashExe",
    "Built UTC: $([DateTime]::UtcNow.ToString('o'))",
    "Validation: VST3 metadata and x86_64-win binary present; Standalone EXE present."
)
Set-Content -LiteralPath (Join-Path $stage "PACKAGE-MANIFEST.txt") -Value $manifest -Encoding UTF8

$zipPath = Join-Path $outputRoot "MAD-BOY-PRAKASH-ULTIMATE-STUDIO-Windows-x64-TEST.zip"
if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zipPath -CompressionLevel Optimal
if (-not (Test-Path -LiteralPath $zipPath)) { throw "The Windows test ZIP was not created." }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $entryNames = @($archive.Entries | ForEach-Object { $_.FullName.Replace('\', '/') })
    if (-not ($entryNames | Where-Object { $_ -match '^VST3/.+\.vst3/Contents/Resources/moduleinfo\.json$' })) {
        throw "ZIP validation failed: VST3 moduleinfo.json is missing."
    }
    if (-not ($entryNames | Where-Object { $_ -match '^VST3/.+\.vst3/Contents/x86_64-win/.+\.vst3$' })) {
        throw "ZIP validation failed: x86_64-win VST3 binary is missing."
    }
    if (-not ($entryNames | Where-Object { $_ -match '^Standalone/.+\.exe$' })) {
        throw "ZIP validation failed: Standalone EXE is missing."
    }
    if (-not ($entryNames -contains "INSTALL.txt") -or -not ($entryNames -contains "PACKAGE-MANIFEST.txt")) {
        throw "ZIP validation failed: install notes or manifest are missing."
    }
}
finally { $archive.Dispose() }
Write-Host "Validated Windows x64 test package: $zipPath"
