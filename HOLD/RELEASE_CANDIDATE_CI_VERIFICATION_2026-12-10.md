# Windows release-candidate verification request

This file marks the verification-only branch for a fresh Windows CI run.

Source baseline: 9d44090867b8bfdf9e64b69670fd0b03599746b8
Consolidated implementation: PR #7 / hold/office-seven-implementation-20261210
Verification alias: PR #8 / verify/office-release-candidate-20261210

Required gates:
1. Windows x64 configure and compile.
2. MBP_CoreTests, with the console logger preserving each failing subsection.
3. VST3 and Standalone packaging.
4. Artifact ZIP creation and upload.

A green automated run does not replace the manual FL Studio 20+ host smoke test, MIDI routing verification, or local Poppler/Tesseract/whisper.cpp dependency checks.

Do not merge this verification PR or the implementation PR until the automated gates pass and the remaining host checks are completed.
