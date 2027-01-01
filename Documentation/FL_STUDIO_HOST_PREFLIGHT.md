# FL Studio host preflight automation

Run from a Windows checkout after the VST3 package has been installed:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\prepare-fl-studio-host-check.ps1
```

Optional: launch the detected FL Studio installation after preflight:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\prepare-fl-studio-host-check.ps1 -LaunchHost
```

The script detects FL Studio and checks that its version is at least 20.7.2, checks for the MAD BOY VST3 bundle, and installs the optional MIDI controller script only when no destination file exists. If a different controller script is already present, it is preserved and is not overwritten. A JSON report is written to the system temporary directory by default.

This is a **preflight helper**, not a claim that FL Studio has accepted the plug-in. It does not scan plug-ins, inspect a live project, create Patcher modules/cables, or verify Event/Audio links. Those operations are not exposed by the documented public MIDI Scripting API. The report explicitly leaves host acceptance and native Patcher graph verification as `NOT_PERFORMED` / `NOT_AUTOMATED`; these gates still require the actual FL Studio host and a real project. No `.fst` binary is synthesized or modified.
