# Changelog

## 0.1.0 – Stage 1
- Established JUCE 8.0.4 / C++17 / CMake project foundation.
- Added VST3 and Standalone targets.
- Added module interfaces/registry, configuration, state, logging and error services.
- Added starter dark/gold editor shell, tests and Windows CI.

## 0.2.0 – Stage 2 interface foundation (in progress)
- Added eight navigable workspaces with page-specific control labels, ranges and units.
- Added contextual help text, tooltips and accessibility descriptions for preview controls.
- Clarified which workspace elements are placeholders pending their engine stages.
- Added the blue/ice rotary control treatment with a moving illuminated indicator.

## Stage 2 – workspace state persistence
- Workspace control values are saved in the plugin configuration tree.
- Existing plugin-state serialization carries those values into the host state blob.
- Added a core test for restoring a saved workspace control value.
