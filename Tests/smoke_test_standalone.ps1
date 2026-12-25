param(
    [string]$BuildRoot = "build",
    [int]$StartupWaitSeconds = 10,
    [int]$CloseWaitSeconds = 15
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

    # A successful startup is not enough: require a real GUI close and clean exit.
    if (-not $process.CloseMainWindow()) {
        throw "Standalone did not expose a closable main window; graceful shutdown could not be requested."
    }

    if (-not $process.WaitForExit($CloseWaitSeconds * 1000)) {
        throw "Standalone did not exit gracefully within $CloseWaitSeconds seconds."
    }

    $process.Refresh()
    if ($process.ExitCode -ne 0) {
        throw "Standalone exited after the close request with exit code $($process.ExitCode)."
    }

    Write-Host "Standalone graceful-shutdown smoke test passed: main window closed and process exited with code 0."
}
finally {
    if ($process) {
        $process.Refresh()
        if (-not $process.HasExited) {
            # Cleanup only; a forced termination never counts as a passing test.
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            $process.WaitForExit()
        }
    }
}
