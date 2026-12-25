param(
    [string]$BuildRoot = "build",
    [int]$StartupWaitSeconds = 10,
    [int]$CloseWaitSeconds = 5
)

$ErrorActionPreference = "Stop"

$standalone = Get-ChildItem -Path $BuildRoot -File -Filter "*.exe" -Recurse |
    Where-Object { $_.FullName -match "MadBoyPrakash_artefacts.*Standalone" } |
    Select-Object -First 1

if (-not $standalone) {
    throw "Standalone executable was not found under the JUCE build artefacts."
}

$process = $null
try {
    $process = Start-Process -FilePath $standalone.FullName -PassThru
    if (-not $process) {
        throw "Windows did not return a process handle for the Standalone application."
    }

    Start-Sleep -Seconds $StartupWaitSeconds
    $process.Refresh()
    if ($process.HasExited) {
        throw "Standalone application exited during startup (exit code: $($process.ExitCode))."
    }

    Write-Host "Standalone startup smoke test passed: process remained alive for $StartupWaitSeconds seconds."

    # Request a normal GUI close first. Force termination is cleanup only.
    [void]$process.CloseMainWindow()
    if (-not $process.WaitForExit($CloseWaitSeconds * 1000)) {
        Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
        $process.WaitForExit()
        Write-Host "Standalone required forced cleanup after the graceful-close window."
    }
}
finally {
    if ($process) {
        $process.Refresh()
        if (-not $process.HasExited) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
        }
    }
}
