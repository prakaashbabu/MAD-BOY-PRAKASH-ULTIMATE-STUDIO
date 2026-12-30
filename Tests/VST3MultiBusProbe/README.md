# Native VST3 multi-bus probe (test-only)

This target is an isolated Steinberg VST3 SDK prototype. It is not the shipping plug-in and is not copied into the user-facing VST3 + Standalone package.

It declares 20 FI composition event outputs plus one FI percussion event output. Every active output emits a deterministic note-on/note-off pair with an explicit VST3 Event.busIndex. The processor has a silent stereo audio output so it can be instantiated as an instrument in common hosts.

Build it only when MBP_BUILD_VST3_MULTIBUS_PROBE=ON. The option is enabled in Windows CI. CTest runs the Steinberg SDK validator against the generated bundle.

The validator proves SDK-level bus enumeration, activation and processor lifecycle behavior. It does not prove FL Studio compatibility or the final JUCE editor/audio adapter. Those remain manual host acceptance gates.

The dependency is pinned to Steinberg VST3 SDK 3.8.1 commit 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96 and only fetches the required base, cmake, pluginterfaces and public.sdk submodules. The SDK and each required submodule are MIT-licensed at their pinned revisions; preserve the relevant license notices if distributing derivative binaries.
