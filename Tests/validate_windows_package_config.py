from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"Windows package contract failed: {message}")


cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
workflow = (ROOT / ".github" / "workflows" / "windows-build.yml").read_text(encoding="utf-8")
packager = ROOT / "scripts" / "package_windows_test.ps1"

require("FORMATS VST3 Standalone" in cmake, "CMake must build both VST3 and Standalone.")
require("COPY_PLUGIN_AFTER_BUILD FALSE" in cmake, "CI packaging must not install into the runner.")
require(packager.is_file(), "PowerShell package script is missing.")
script = packager.read_text(encoding="utf-8")
for token in ("moduleinfo.json", "x86_64-win", "Standalone", "Get-FileHash",
              "Compress-Archive", "ZipFile]::OpenRead", "PACKAGE-MANIFEST.txt"):
    require(token in script, f"packager is missing required validation: {token}")
require("build_windows_test_package" in workflow, "Manual package input is missing.")
require("default: true" in workflow, "Manual validation package should be enabled by default.")
require("package_windows_test.ps1" in workflow, "Workflow does not invoke the package script.")
require("MAD-BOY-PRAKASH-ULTIMATE-STUDIO-Windows-x64-TEST.zip" in workflow,
        "Workflow artifact path does not match the test package.")
require("actions/upload-artifact@v4" in workflow, "Workflow must upload the validated ZIP.")

print("Windows VST3 + Standalone package contract: OK")
