[CmdletBinding()]
param(
    [string]$ToolRoot = (Join-Path $env:LOCALAPPDATA "MadBoyPrakash\OfficeTools"),
    [ValidateSet("small", "medium", "large-v3")]
    [string]$WhisperModel = "small"
)
$ErrorActionPreference = "Stop"
function Add-UserPath([string]$Directory) {
    if (-not (Test-Path $Directory)) { return }
    $current = [Environment]::GetEnvironmentVariable("Path", "User")
    $parts = @($current -split ";" | Where-Object { $_ })
    if ($parts -notcontains $Directory) { [Environment]::SetEnvironmentVariable("Path", (($parts + $Directory) -join ";"), "User") }
    if (($env:Path -split ";") -notcontains $Directory) { $env:Path = "$Directory;$env:Path" }
}
if (-not (Get-Command winget -ErrorAction SilentlyContinue)) { throw "WinGet is unavailable; install Microsoft's App Installer first." }
New-Item -ItemType Directory -Force -Path $ToolRoot | Out-Null
Write-Host "Installing Poppler, Tesseract and Pandoc..."
winget install --id oschwartz10612.Poppler --exact --source winget --accept-package-agreements --accept-source-agreements
winget install --id tesseract-ocr.tesseract --exact --source winget --accept-package-agreements --accept-source-agreements
winget install --id JohnMacFarlane.Pandoc --exact --source winget --accept-package-agreements --accept-source-agreements
$searchRoots = @("$env:LOCALAPPDATA\Microsoft\WinGet\Packages", "$env:ProgramFiles", [Environment]::GetFolderPath("ProgramFilesX86"))
$tesseractCommand = Get-Command tesseract.exe -ErrorAction SilentlyContinue
if (-not $tesseractCommand) {
    $found = Get-ChildItem $searchRoots -Filter tesseract.exe -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { Add-UserPath $found.DirectoryName; $tesseractCommand = $found }
}
if (-not $tesseractCommand) { throw "Tesseract executable was not located after installation." }
$tesseractExePath = if ($tesseractCommand -is [System.IO.FileInfo]) { $tesseractCommand.FullName } else { $tesseractCommand.Source }
$tesseractDirectory = Split-Path -Parent $tesseractExePath
Add-UserPath $tesseractDirectory
$tessdata = Join-Path $tesseractDirectory "tessdata"
New-Item -ItemType Directory -Force -Path $tessdata | Out-Null
foreach ($language in @("eng", "hin", "ori")) {
    $target = Join-Path $tessdata "$language.traineddata"
    if (-not (Test-Path $target)) { Invoke-WebRequest "https://github.com/tesseract-ocr/tessdata_best/raw/main/$language.traineddata" -OutFile $target }
}
[Environment]::SetEnvironmentVariable("TESSDATA_PREFIX", $tessdata, "User")
$env:TESSDATA_PREFIX = $tessdata
Write-Host "Finding official whisper.cpp Windows CPU build..."
$releases = Invoke-RestMethod -Headers @{ "User-Agent" = "MAD-BOY-PRAKASH-Office-Setup" } -Uri "https://api.github.com/repos/ggml-org/whisper.cpp/releases?per_page=30"
$release = $releases | Where-Object { $_.tag_name -match '^b\d+$' } | Select-Object -First 1
if (-not $release) { throw "No official whisper.cpp build release was found." }
$asset = $release.assets | Where-Object { $_.name -eq "whisper-bin-x64.zip" } | Select-Object -First 1
if (-not $asset) { throw "Latest whisper.cpp build has no whisper-bin-x64.zip asset." }
$whisperDir = Join-Path $ToolRoot "whisper"
New-Item -ItemType Directory -Force -Path $whisperDir | Out-Null
$zip = Join-Path $ToolRoot "whisper-windows.zip"
Invoke-WebRequest $asset.browser_download_url -OutFile $zip
Expand-Archive -Path $zip -DestinationPath $whisperDir -Force
Remove-Item $zip -Force
$whisperExe = Get-ChildItem $whisperDir -Filter whisper-cli.exe -File -Recurse | Select-Object -First 1
if (-not $whisperExe) { throw "whisper-cli.exe was not found in the downloaded archive." }
Add-UserPath $whisperExe.DirectoryName
$modelDir = Join-Path $ToolRoot "models"
New-Item -ItemType Directory -Force -Path $modelDir | Out-Null
$modelFile = Join-Path $modelDir "ggml-$WhisperModel.bin"
if (-not (Test-Path $modelFile)) {
    Write-Host "Downloading Whisper model '$WhisperModel'..."
    Invoke-WebRequest "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-$WhisperModel.bin" -OutFile $modelFile
}
$pandocCommand = Get-Command pandoc.exe -ErrorAction SilentlyContinue
if (-not $pandocCommand) {
    $pandocCommand = Get-ChildItem $searchRoots -Filter pandoc.exe -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($pandocCommand) { Add-UserPath $pandocCommand.DirectoryName }
}
if (-not $pandocCommand) { throw "Pandoc executable was not located after installation." }
$popplerCommand = Get-Command pdftotext.exe -ErrorAction SilentlyContinue
if (-not $popplerCommand) {
    $popplerCommand = Get-ChildItem $searchRoots -Filter pdftotext.exe -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($popplerCommand) { Add-UserPath $popplerCommand.DirectoryName }
}
if (-not $popplerCommand) { throw "pdftotext.exe was not located after Poppler installation." }
Write-Host "Ready. Poppler: $($popplerCommand.Source)"
Write-Host "Tesseract: $tesseractExePath"
Write-Host "Pandoc: $($pandocCommand.Source)"
Write-Host "Whisper: $($whisperExe.FullName)"
Write-Host "Model: $modelFile"
Write-Host "Tesseract languages: eng, hin, ori. Restart FL Studio and MAD BOY PRAKASH."
