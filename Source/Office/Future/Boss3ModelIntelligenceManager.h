#pragma once
#include "Boss3Core.h"

namespace mbp::office
{
struct Boss3ModelPackageInfo
{
    juce::String modelId, family, version, purpose, architecture;
    juce::String runtime, minimumRuntimeVersion, precision;
    juce::String licenseId, licenseUrl, weightsPath, weightsSha256;
    juce::int64 weightsBytes = 0, requiredMemoryMegabytes = 0;
    bool gpuCapable = false;
    juce::StringArray supportedQuantization;
    juce::String summary() const;
};

/**
 * Metadata, integrity and compatibility gate for locally supplied model packages.
 * It never downloads weights, executes model code, or performs quantization.
 */
class Boss3ModelIntelligenceManager final
{
public:
    static bool inspectPackageManifest(const juce::File& manifest,
                                       Boss3ModelPackageInfo& result,
                                       juce::String& report);
    static bool activateVerifiedLocalPackage(const Boss3ModelPackageInfo& packageInfo,
        const juce::StringArray& BOSS2ReviewedLicenseIds,
        const Boss3HardwareProfile& hardware, Boss3ModelRegistry& registry,
        juce::String& report);
    static juce::String catalogSummary(const Boss3ModelRegistry& registry,
                                       const Boss3HardwareProfile& hardware);
    static juce::String compatibilitySummary(const Boss3ModelPackageInfo& packageInfo,
                                             const Boss3HardwareProfile& hardware);
};
}
