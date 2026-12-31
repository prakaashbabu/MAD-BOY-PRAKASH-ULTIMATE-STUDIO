# Windows x64 validation package

The Windows workflow always configures, builds and runs the automated CTest suite.
A manually dispatched workflow additionally creates a **test package** by default, after
those checks pass. Push-triggered CI runs do not publish a package artifact.

The package contains:

- The complete JUCE .vst3 bundle, including Contents/Resources/moduleinfo.json
  and the Contents/x86_64-win plug-in binary.
- The Standalone .exe.
- INSTALL.txt with FL Studio scan and test instructions.
- PACKAGE-MANIFEST.txt with the source commit and SHA-256 hashes.

The packaging script rejects missing or ambiguous build outputs and reopens the ZIP
to verify that the VST3 metadata, Windows x64 binary, Standalone executable and
documentation are actually present.

This artifact is a **validation build**, not a final release. Automated packaging
cannot replace a manual FL Studio scan, plug-in load, MIDI routing and Standalone
launch test on the target PC.
