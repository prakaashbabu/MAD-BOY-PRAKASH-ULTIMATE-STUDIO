#include "Boss3ModelIntelligenceManager.h"
#include <juce_cryptography/juce_cryptography.h>

namespace mbp::office
{
namespace
{
juce::String requiredString(juce::DynamicObject* object, const juce::Identifier& key)
{
    return object->getProperty(key).toString().trim();
}
bool safeRelativeWeightsPath(const juce::String& path)
{
    if (path.trim().isEmpty() || juce::File::isAbsolutePath(path))
        return false;

    const auto normalized = path.replaceCharacter('\\', '/');
    if (normalized.startsWith("/") || normalized.contains(":"))
        return false;

    juce::StringArray segments;
    segments.addTokens(normalized, "/", "");
    if (segments.isEmpty())
        return false;
    for (const auto& segment : segments)
        if (segment.isEmpty() || segment == "." || segment == "..")
            return false;
    return true;
}
juce::String normalizedSha(const juce::String& value) { return value.trim().toLowerCase(); }
}

juce::String Boss3ModelPackageInfo::summary() const
{
    return modelId + " " + version + " (" + family + "); architecture=" + architecture
        + "; runtime=" + runtime + " " + minimumRuntimeVersion + "; precision=" + precision
        + "; weights=" + juce::String(weightsBytes) + " bytes; required RAM="
        + juce::String(requiredMemoryMegabytes) + " MB; license=" + licenseId
        + "; GPU declared=" + juce::String(gpuCapable ? "yes" : "no");
}

bool Boss3ModelIntelligenceManager::inspectPackageManifest(const juce::File& manifest,
    Boss3ModelPackageInfo& result, juce::String& report)
{
    result = {};
    if (!manifest.existsAsFile() || manifest.getSize() <= 0 || manifest.getSize() > 256 * 1024)
    { report = "Model package manifest must be an existing file no larger than 256 KiB."; return false; }
    const auto parsed = juce::JSON::parse(manifest.loadFileAsString());
    auto* object = parsed.getDynamicObject();
    if (object == nullptr || (int)object->getProperty("schemaVersion") != 1)
    { report = "Invalid model package manifest or unsupported schemaVersion."; return false; }

    result.modelId = requiredString(object, "modelId");
    result.family = requiredString(object, "family");
    result.version = requiredString(object, "version");
    result.purpose = requiredString(object, "purpose");
    result.architecture = requiredString(object, "architecture");
    result.runtime = requiredString(object, "runtime");
    result.minimumRuntimeVersion = requiredString(object, "minimumRuntimeVersion");
    result.precision = requiredString(object, "precision");
    result.licenseId = requiredString(object, "licenseId");
    result.licenseUrl = requiredString(object, "licenseUrl");
    result.weightsPath = requiredString(object, "weightsPath");
    result.weightsSha256 = normalizedSha(requiredString(object, "weightsSha256"));
    result.weightsBytes = (juce::int64)object->getProperty("weightsBytes");
    result.requiredMemoryMegabytes = (juce::int64)object->getProperty("requiredMemoryMegabytes");
    result.gpuCapable = (bool)object->getProperty("gpuCapable");
    const auto quantization = object->getProperty("supportedQuantization").getArray();
    if (quantization != nullptr)
        for (const auto& q : *quantization) result.supportedQuantization.add(q.toString());

    if (result.modelId.isEmpty() || result.family.isEmpty() || result.version.isEmpty()
        || result.purpose.isEmpty() || result.architecture.isEmpty() || result.runtime.isEmpty()
        || result.precision.isEmpty() || result.licenseId.isEmpty() || result.licenseUrl.isEmpty()
        || !safeRelativeWeightsPath(result.weightsPath) || result.weightsBytes <= 0
        || result.requiredMemoryMegabytes < 0 || result.weightsSha256.length() != 64
        || !result.weightsSha256.containsOnly("0123456789abcdef"))
    { report = "Manifest is incomplete or contains an unsafe weights path, invalid SHA-256, or invalid size."; return false; }

    const auto weights = manifest.getParentDirectory().getChildFile(result.weightsPath).getFullPathName();
    const auto file = juce::File(weights);
    if (!file.existsAsFile() || file.getSize() != result.weightsBytes)
    { report = "Package weights are missing or their byte size differs from the manifest."; return false; }
    juce::FileInputStream stream(file);
    if (!stream.openedOk()) { report = "Could not open model weights for integrity inspection."; return false; }
    juce::SHA256 hash(stream);
    if (!hash.toHexString().equalsIgnoreCase(result.weightsSha256))
    { report = "Model weights SHA-256 does not match the package manifest."; return false; }
    result.weightsPath = file.getFullPathName();
    report = "Integrity check passed. " + result.summary()
        + ". License is metadata only until BOSS-2 reviews and approves its identifier.";
    return true;
}

juce::String Boss3ModelIntelligenceManager::compatibilitySummary(
    const Boss3ModelPackageInfo& p, const Boss3HardwareProfile& hardware)
{
    juce::String result = "CPU: supported as a declared execution target; runtime integration must still be installed. ";
    if (p.runtime != "ONNX Runtime" && p.runtime != "PyTorch" && p.runtime != "TensorFlow Lite")
        result << "Runtime is not in the recognized compatibility catalog. ";
    if (p.gpuCapable)
        result << (hardware.gpuRuntimeAvailable
            ? "GPU metadata is compatible with a detected backend, but model-specific provider validation is still required. "
            : "GPU requested by package but no GPU runtime is linked; CPU fallback only. ");
    else result << "Package declares no GPU execution. ";
    if (p.requiredMemoryMegabytes > 0 && hardware.memoryMegabytes > 0
        && p.requiredMemoryMegabytes > hardware.memoryMegabytes)
        result << "WARNING: declared memory requirement exceeds detected system memory. ";
    else if (hardware.memoryMegabytes <= 0)
        result << "System RAM capacity is unknown; memory fit cannot be confirmed. ";
    result << "Quantization options are descriptive metadata; no conversion or optimization is performed.";
    return result;
}

bool Boss3ModelIntelligenceManager::activateVerifiedLocalPackage(const Boss3ModelPackageInfo& p,
    const juce::StringArray& reviewedIds, const Boss3HardwareProfile& hardware,
    Boss3ModelRegistry& registry, juce::String& report)
{
    bool approved = false;
    for (const auto& id : reviewedIds)
        if (id.trim().equalsIgnoreCase(p.licenseId)) { approved = true; break; }
    if (!approved)
    { report = "Activation blocked: BOSS-2 has not supplied this license ID in its reviewed allow-list."; return false; }
    if (!juce::File::isAbsolutePath(p.weightsPath) || p.weightsBytes <= 0
        || p.weightsSha256.length() != 64
        || !p.weightsSha256.containsOnly("0123456789abcdef"))
    { report = "Activation blocked: package weight path, size or SHA-256 metadata is invalid."; return false; }
    const juce::File weights(p.weightsPath);
    if (!weights.existsAsFile() || weights.getSize() != p.weightsBytes)
    { report = "Activation blocked: model weights are missing or their size changed after inspection."; return false; }
    juce::FileInputStream weightStream(weights);
    if (!weightStream.openedOk())
    { report = "Activation blocked: model weights could not be reopened for integrity verification."; return false; }
    const juce::SHA256 weightHash(weightStream);
    if (!weightHash.toHexString().equalsIgnoreCase(p.weightsSha256))
    { report = "Activation blocked: model weights SHA-256 changed after package inspection."; return false; }
    if (p.requiredMemoryMegabytes > 0 && hardware.memoryMegabytes > 0
        && p.requiredMemoryMegabytes > hardware.memoryMegabytes)
    { report = "Activation blocked: declared model memory requirement exceeds detected RAM."; return false; }
    Boss3ModelDescriptor descriptor;
    descriptor.modelId = p.modelId; descriptor.family = p.family; descriptor.purpose = p.purpose;
    descriptor.version = p.version; descriptor.licenseId = p.licenseId;
    descriptor.weightsPath = p.weightsPath; descriptor.expectedMemoryMegabytes = p.requiredMemoryMegabytes;
    juce::String error;
    if (!registry.registerModel(descriptor, error))
    { report = "Model registry rejected package: " + error; return false; }
    if (!registry.setLocalWeights(p.modelId, juce::File(p.weightsPath), p.licenseId, error))
    { report = "Local package remains disabled: " + error; return false; }
    report = "Package metadata and weight integrity accepted; local model is registered. "
        + compatibilitySummary(p, hardware)
        + " Model inference is not enabled until a matching runtime adapter is integrated.";
    return true;
}

juce::String Boss3ModelIntelligenceManager::catalogSummary(const Boss3ModelRegistry& registry,
    const Boss3HardwareProfile& hardware)
{
    juce::String result = "PRO VIDYA MODEL INTELLIGENCE MANAGER\n"
        + hardware.summary() + "\n";
    for (const auto& model : registry.all())
    {
        result << model.modelId << " | " << model.family << " | " << model.version
               << " | " << (model.enabled ? "registered locally" : "not enabled")
               << " | license: " << (model.licenseId.isEmpty() ? "not reviewed" : model.licenseId)
               << " | " << model.purpose << "\n";
    }
    result << "Network downloads: disabled by default. No model weights are bundled. "
           << "No model inference runtime or GPU provider is activated by this manager.";
    return result;
}
}
