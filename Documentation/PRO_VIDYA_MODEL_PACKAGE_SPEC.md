# PRO VIDYA — Model Package Installation Specification

**Product rule:** MAD BOY is one VST3 + Standalone application. BOSS-1, BOSS-2, BOSS-3/PRO VIDYA and Chamber Assistant are internal modules. They are never separate plug-in installers.

## What is installed separately

Only optional large AI model packages (weights) and, where required, their compatible inference runtime/provider are installed on the user's PC. The plug-in remains useful without them through its existing deterministic/offline foundations. Missing models must be shown as unavailable; the application must never fabricate model-backed results.

## User workflow

1. Open MAD BOY → Settings → PRO VIDYA → Model Manager.
2. The catalog displays model purpose, package size, estimated RAM/VRAM, supported CPU/GPU backends, offline status, exact license and whether commercial use/redistribution are permitted.
3. The user can choose **Install Recommended Free Pack** or install individual models. The recommended pack contains only packages whose exact model-code and weight licenses have been reviewed and whose use is free for the intended MAD BOY distribution/use case. If no package meets that gate, the button must say that no approved pack is currently available rather than silently substituting a paid or restricted model.
4. Before downloading, show the total download size, destination, required disk space, runtime requirements and license terms. Require explicit confirmation.
5. Download to a staging directory; verify HTTPS source, expected byte count and SHA-256; reject path traversal, archive bombs, symlinks escaping the package root, duplicate/ambiguous files and mismatched manifests.
6. Install atomically into the user-selected model directory. Preserve the previous working version until the new package passes validation; support rollback and uninstall without deleting user projects or learning data.
7. Ask BOSS-2 to review the exact license identifier before activation. Never auto-approve a license merely because the package is labelled open source.
8. After installation, test runtime availability and model compatibility before marking the model **Ready**. “Installed” and “Inference Ready” are separate states.
9. Once weights and runtime are installed, supported inference must work with the network disconnected. Network/online AI stays OFF unless the user explicitly enables it.

## Package manifest contract

Schema version 1 must include:
- modelId, family, version, purpose, architecture
- runtime, minimumRuntimeVersion, precision, supported execution providers
- weightsPath, exact weightsBytes, weightsSha256
- requiredMemoryMegabytes and optional VRAM estimate
- licenseId, licenseUrl, codeLicenseId, weightsLicenseId
- source/release URL, publisher, release date and package format
- offline-use, commercial-use and redistribution flags, each backed by a reviewed license record

The current Boss3ModelIntelligenceManager::inspectPackageManifest already validates a local manifest, a safe relative weights path, byte size and SHA-256. Its current schema is narrower than the complete contract above. Extend it only with matching tests and a migration strategy; do not break existing schema-v1 packages silently.

## Safety, privacy and reliability

- Network downloads are opt-in and never start automatically.
- No model weights are bundled into the VST binary or Git repository.
- Do not send user audio, MIDI, documents or model prompts to a server in offline mode.
- Verify archives before extraction; extract only beneath a canonical staging root.
- Enforce disk-space and memory checks; do not load a model on the audio callback or in processBlock().
- Run downloads, extraction, model loading and inference on controlled worker threads. Keep real-time audio processing isolated.
- CPU fallback is shown only when that model/runtime actually supports CPU execution. GPU availability requires a working provider, not just a manifest flag.
- Model inference readiness must be reported separately from package integrity and registry activation.

## Implementation gates still required

1. Extend the package manifest and trusted catalog with provenance and separate code/weights license fields.
2. Add a background download service with explicit opt-in, resumable transfers, cancellation, TLS validation and SHA-256 verification.
3. Add safe archive extraction, atomic install, rollback and uninstall.
4. Add a model-manager UI and a one-click pack planner that totals sizes and checks all license/runtime/hardware gates before proceeding.
5. Integrate actual inference adapters for each supported model family and test CPU/GPU provider compatibility.
6. Add offline acceptance tests that disconnect networking after install and verify real inference output.
7. Verify FL Studio/VST stability and audio-thread isolation.

## Honest current status

The repository currently has model metadata/catalog registration and local package manifest/integrity/license-gate scaffolding. It does **not** yet download or install model packages, integrate an inference runtime, or execute model inference. Therefore no model should currently be described as ready for offline AI inference. This specification records the required end state; it is not a claim that those implementation gates have been completed.