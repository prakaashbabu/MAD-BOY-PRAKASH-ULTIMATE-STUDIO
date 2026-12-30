#include "Boss3Core.h"
#include <algorithm>
#include <cmath>

namespace mbp::office {
namespace {
juce::String stateName(Boss3ModelState state) {
    switch (state) {
        case Boss3ModelState::AvailableLocally: return "available-locally";
        case Boss3ModelState::Disabled: return "disabled";
        case Boss3ModelState::LicenseUnverified: return "license-unverified";
        default: return "catalog-only";
    }
}
Boss3ModelState parseState(const juce::String& value) {
    if (value == "available-locally") return Boss3ModelState::AvailableLocally;
    if (value == "disabled") return Boss3ModelState::Disabled;
    if (value == "license-unverified") return Boss3ModelState::LicenseUnverified;
    return Boss3ModelState::CatalogOnly;
}
}

juce::String Boss3HardwareProfile::summary() const {
    return "CPU logical cores: " + juce::String(logicalCpuCores)
        + "; recommended CPU workers: " + juce::String(recommendedCpuWorkers)
        + "; GPU runtime: " + (gpuRuntimeAvailable ? gpuBackend : juce::String("not detected/configured"))
        + (memoryMegabytes > 0 ? "; RAM: " + juce::String(memoryMegabytes) + " MB" : "; RAM: unknown");
}

Boss3HardwareProfile Boss3SystemHardwareProbe::detect() const {
    Boss3HardwareProfile result;
    result.logicalCpuCores = juce::jmax(1u, std::thread::hardware_concurrency());
    // Reserve one logical core for the host/GUI/audio thread whenever possible.
    result.recommendedCpuWorkers = result.logicalCpuCores > 2 ? result.logicalCpuCores - 1 : 1;
    // GPU execution is opt-in and only enabled after a concrete backend is integrated.
    result.gpuRuntimeAvailable = false;
    result.gpuBackend = "no supported runtime linked";
    return result;
}

bool Boss3ModelRegistry::registerModel(const Boss3ModelDescriptor& descriptor, juce::String& error) {
    error.clear();
    if (descriptor.modelId.trim().isEmpty() || descriptor.family.trim().isEmpty()
        || descriptor.purpose.trim().isEmpty() || descriptor.expectedMemoryMegabytes < 0) {
        error = "Model registration requires an ID, family, purpose and non-negative memory estimate.";
        return false;
    }
    if (descriptor.enabled || descriptor.state == Boss3ModelState::AvailableLocally) {
        const juce::File weights(descriptor.weightsPath);
        if (!descriptor.enabled || descriptor.state != Boss3ModelState::AvailableLocally
            || descriptor.licenseId.trim().isEmpty() || !weights.existsAsFile() || weights.getSize() <= 0) {
            error = "An active local model requires an existing non-empty weights file and a reviewed license ID.";
            return false;
        }
    } else if (descriptor.state == Boss3ModelState::LicenseUnverified && descriptor.enabled) {
        error = "A model with an unverified license cannot be enabled.";
        return false;
    }
    for (auto& existing : models) {
        if (existing.modelId.equalsIgnoreCase(descriptor.modelId)) {
            existing = descriptor;
            return true;
        }
    }
    models.add(descriptor);
    return true;
}

bool Boss3ModelRegistry::setLocalWeights(const juce::String& modelId, const juce::File& weights,
                                        const juce::String& verifiedLicenseId, juce::String& error) {
    auto* descriptor = const_cast<Boss3ModelDescriptor*>(find(modelId));
    if (descriptor == nullptr) { error = "Unknown model ID."; return false; }
    if (!weights.existsAsFile() || weights.getSize() <= 0) { error = "Model weights file is missing or empty."; return false; }
    if (verifiedLicenseId.trim().isEmpty() || descriptor->licenseId.trim().isEmpty()
        || !verifiedLicenseId.trim().equalsIgnoreCase(descriptor->licenseId.trim())) {
        descriptor->state = Boss3ModelState::LicenseUnverified;
        descriptor->enabled = false;
        error = "Model remains disabled: a matching, reviewed license identifier is required.";
        return false;
    }
    descriptor->weightsPath = weights.getFullPathName();
    descriptor->state = Boss3ModelState::AvailableLocally;
    descriptor->enabled = true;
    return true;
}

const Boss3ModelDescriptor* Boss3ModelRegistry::find(const juce::String& modelId) const noexcept {
    for (const auto& model : models) if (model.modelId.equalsIgnoreCase(modelId)) return &model;
    return nullptr;
}
juce::Array<Boss3ModelDescriptor> Boss3ModelRegistry::all() const { return models; }

bool Boss3ModelRegistry::save(const juce::File& destination, juce::String& error) const {
    auto* root = new juce::DynamicObject();
    root->setProperty("schemaVersion", 1);
    juce::Array<juce::var> rows;
    for (const auto& model : models) {
        auto* row = new juce::DynamicObject();
        row->setProperty("modelId", model.modelId); row->setProperty("family", model.family);
        row->setProperty("purpose", model.purpose); row->setProperty("version", model.version);
        row->setProperty("licenseId", model.licenseId); row->setProperty("weightsPath", model.weightsPath);
        row->setProperty("expectedMemoryMegabytes", model.expectedMemoryMegabytes);
        row->setProperty("state", stateName(model.state)); row->setProperty("enabled", model.enabled);
        rows.add(juce::var(row));
    }
    root->setProperty("models", rows);
    if (!destination.getParentDirectory().createDirectory().wasOk() && !destination.getParentDirectory().isDirectory()) {
        error = "Could not create model registry directory."; return false;
    }
    if (!destination.replaceWithText(juce::JSON::toString(juce::var(root), true))) {
        error = "Could not write model registry."; return false;
    }
    return true;
}

bool Boss3ModelRegistry::load(const juce::File& source, juce::String& error) {
    if (!source.existsAsFile()) return true;
    const auto parsed = juce::JSON::parse(source.loadFileAsString());
    auto* rootObject = parsed.getDynamicObject();
    if (rootObject == nullptr || (int) rootObject->getProperty("schemaVersion") != 1) {
        error = "Model registry is invalid or uses an unsupported schema."; return false;
    }
    const auto value = rootObject->getProperty("models");
    const auto* rows = value.getArray();
    if (rows == nullptr) { error = "Model registry model list is invalid."; return false; }
    juce::Array<Boss3ModelDescriptor> loaded;
    for (const auto& item : *rows) {
        auto* row = item.getDynamicObject();
        if (row == nullptr) { error = "Model registry contains an invalid record."; return false; }
        Boss3ModelDescriptor model;
        model.modelId = row->getProperty("modelId").toString();
        model.family = row->getProperty("family").toString();
        model.purpose = row->getProperty("purpose").toString();
        model.version = row->getProperty("version").toString();
        model.licenseId = row->getProperty("licenseId").toString();
        model.weightsPath = row->getProperty("weightsPath").toString();
        model.expectedMemoryMegabytes = (juce::int64) row->getProperty("expectedMemoryMegabytes");
        const auto stateText = row->getProperty("state").toString().trim().toLowerCase();
        model.state = parseState(stateText);
        if (stateName(model.state) != stateText) {
            error = "Model registry contains an unknown model state.";
            return false;
        }
        model.enabled = (bool) row->getProperty("enabled");
        if (model.modelId.trim().isEmpty() || model.family.trim().isEmpty()
            || model.purpose.trim().isEmpty() || model.expectedMemoryMegabytes < 0) {
            error = "Model registry contains incomplete or invalid model metadata.";
            return false;
        }
        for (const auto& previous : loaded) {
            if (previous.modelId.equalsIgnoreCase(model.modelId)) {
                error = "Model registry contains a duplicate model ID: " + model.modelId;
                return false;
            }
        }
        if (model.enabled || model.state == Boss3ModelState::AvailableLocally) {
            const juce::File weights(model.weightsPath);
            if (!model.enabled || model.state != Boss3ModelState::AvailableLocally
                || model.licenseId.trim().isEmpty() || !weights.existsAsFile() || weights.getSize() <= 0) {
                error = "Model registry attempts to activate weights without a valid local file and reviewed license.";
                return false;
            }
        } else if (model.state == Boss3ModelState::LicenseUnverified && model.enabled) {
            error = "Model registry cannot enable a model with an unverified license.";
            return false;
        }
        loaded.add(model);
    }
    models = loaded;
    return true;
}

void Boss3ModelRegistry::addRecommendedCatalog() {
    const struct { const char* id; const char* family; const char* purpose; } entries[] = {
        {"MERT", "MERT", "Music representation and audio embeddings"},
        {"MT3", "MT3", "Audio-to-MIDI transcription research"},
        {"Demucs", "Demucs", "Music source separation"},
        {"BS-RoFormer", "BS-RoFormer", "Music source separation"},
        {"MOSS-Music", "MOSS-Music", "Music understanding and representation"}
    };
    for (const auto& entry : entries) {
        Boss3ModelDescriptor model;
        model.modelId = entry.id; model.family = entry.family; model.purpose = entry.purpose;
        model.state = Boss3ModelState::CatalogOnly; model.enabled = false;
        juce::String ignored; registerModel(model, ignored);
    }
}

bool Boss3Config::validate(juce::String& error) const {
    if (maximumInputBytes <= 0 || maximumInputBytes > 400LL * 1024LL * 1024LL) {
        error = "Maximum input size must be between 1 byte and 400 MiB."; return false;
    }
    if (researchMode != Boss3ResearchMode::Balanced && researchMode != Boss3ResearchMode::Ultra) {
        error = "BOSS-3 research mode is invalid."; return false;
    }
    if (!std::isfinite(confidenceThreshold) || confidenceThreshold < 0.50 || confidenceThreshold > 1.0) {
        error = "Confidence threshold must be between 0.50 and 1.00."; return false;
    }
    if (maximumCpuWorkers < 0 || maximumCpuWorkers > 256 || minimumFreeWorkers < 0 || minimumFreeWorkers > 64) {
        error = "CPU worker limits are outside the supported range."; return false;
    }
    if (stagingDirectory == juce::File()) { error = "BOSS-3 staging directory is not configured."; return false; }
    if (whisperModelPath.length() > 32768) {
        error = "Whisper model path exceeds the supported path length."; return false;
    }
    if (allowNetworkModelDownloads && offlineFirst) {
        error = "Offline-first mode forbids background model downloads; change the explicit policy before enabling downloads."; return false;
    }
    return true;
}

void Boss3SpeedController::configure(const Boss3HardwareProfile& profile, int requestedMaximumWorkers) {
    hardware = profile;
    const auto automatic = (int) juce::jmax(1u, profile.recommendedCpuWorkers);
    maximumWorkerCount = juce::jlimit(1, juce::jmax(1, (int) profile.logicalCpuCores),
                                  requestedMaximumWorkers > 0 ? requestedMaximumWorkers : automatic);
}
void Boss3SpeedController::setBackendPreference(Boss3ComputeBackend value) noexcept { preference = value; }
Boss3ComputeBackend Boss3SpeedController::selectedBackend() const noexcept {
    if (preference == Boss3ComputeBackend::Cpu) return Boss3ComputeBackend::Cpu;
    if (preference == Boss3ComputeBackend::Gpu)
        return hardware.gpuRuntimeAvailable ? Boss3ComputeBackend::Gpu : Boss3ComputeBackend::Cpu;
    return hardware.gpuRuntimeAvailable ? Boss3ComputeBackend::Gpu : Boss3ComputeBackend::Cpu;
}
int Boss3SpeedController::workerCountForTask(int requestedWorkers, bool memoryHeavy) const noexcept {
    const int cap = memoryHeavy ? juce::jmax(1, maximumWorkerCount / 2) : maximumWorkerCount;
    return juce::jlimit(1, cap, requestedWorkers > 0 ? requestedWorkers : cap);
}

bool Boss3Core::loadSettings(juce::String& error) {
    const auto file = root.getChildFile("boss3-settings.json");
    if (!file.existsAsFile()) return true;
    if (file.getSize() <= 0 || file.getSize() > 64 * 1024) {
        error = "BOSS-3 settings file is empty or exceeds the 64 KiB safety limit.";
        return false;
    }
    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    auto* object = parsed.getDynamicObject();
    if (object == nullptr || (int)object->getProperty("schemaVersion") != 1) {
        error = "BOSS-3 settings are invalid or use an unsupported schema.";
        return false;
    }
    settings.maximumInputBytes = (juce::int64)object->getProperty("maximumInputBytes");
    const auto researchMode = object->getProperty("researchMode").toString().trim().toLowerCase();
    if (researchMode == "ultra") settings.researchMode = Boss3ResearchMode::Ultra;
    else if (researchMode == "balanced") settings.researchMode = Boss3ResearchMode::Balanced;
    else if (researchMode.isNotEmpty()) { error = "BOSS-3 research mode is invalid."; return false; }
    const auto thresholdValue = object->getProperty("confidenceThreshold");
    if (!thresholdValue.isVoid()) settings.confidenceThreshold = (double)thresholdValue;
    settings.maximumCpuWorkers = (int)object->getProperty("maximumCpuWorkers");
    settings.minimumFreeWorkers = (int)object->getProperty("minimumFreeWorkers");
    settings.offlineFirst = (bool)object->getProperty("offlineFirst");
    settings.gpuRequested = (bool)object->getProperty("gpuRequested");
    settings.allowNetworkModelDownloads = (bool)object->getProperty("allowNetworkModelDownloads");
    settings.whisperModelPath = object->getProperty("whisperModelPath").toString(); // Missing in schema-v1 files means no model selected.
    const auto stagingPath = object->getProperty("stagingDirectory").toString().trim();
    settings.stagingDirectory = stagingPath.isNotEmpty() ? juce::File(stagingPath)
                                                           : root.getChildFile("Staging");
    return settings.validate(error);
}

bool Boss3Core::saveSettings(juce::String& error) const {
    auto* object = new juce::DynamicObject();
    object->setProperty("schemaVersion", 1);
    object->setProperty("maximumInputBytes", settings.maximumInputBytes);
    object->setProperty("researchMode", settings.researchMode == Boss3ResearchMode::Ultra ? "ultra" : "balanced");
    object->setProperty("confidenceThreshold", settings.confidenceThreshold);
    object->setProperty("maximumCpuWorkers", settings.maximumCpuWorkers);
    object->setProperty("minimumFreeWorkers", settings.minimumFreeWorkers);
    object->setProperty("offlineFirst", settings.offlineFirst);
    object->setProperty("gpuRequested", settings.gpuRequested);
    object->setProperty("allowNetworkModelDownloads", settings.allowNetworkModelDownloads);
    object->setProperty("whisperModelPath", settings.whisperModelPath);
    object->setProperty("stagingDirectory", settings.stagingDirectory.getFullPathName());
    const auto destination = root.getChildFile("boss3-settings.json");
    if (!destination.replaceWithText(juce::JSON::toString(juce::var(object), true))) {
        error = "Could not persist BOSS-3 settings.";
        return false;
    }
    return true;
}

Boss3Core::Boss3Core(juce::File dataRoot) : root(std::move(dataRoot)) {
    settings.stagingDirectory = root.getChildFile("Staging");
}
bool Boss3Core::initialise(juce::String& error) {
    error.clear();
    if (root == juce::File() || (!root.exists() && !root.createDirectory().wasOk()) || !root.isDirectory()) {
        error = "BOSS-3 data directory could not be created."; return false;
    }
    if (!loadSettings(error)) return false;
    if (!settings.stagingDirectory.createDirectory().wasOk() && !settings.stagingDirectory.isDirectory()) {
        error = "BOSS-3 staging directory could not be created."; return false;
    }
    if (!settings.validate(error) || !saveSettings(error)) return false;
    Boss3SystemHardwareProbe probe;
    profile = probe.detect();
    int requestedWorkers = settings.maximumCpuWorkers;
    if (requestedWorkers <= 0)
        requestedWorkers = settings.researchMode == Boss3ResearchMode::Ultra
            ? static_cast<int>(profile.recommendedCpuWorkers)
            : juce::jmax(1, static_cast<int>(profile.recommendedCpuWorkers) / 2);
    speed.configure(profile, requestedWorkers);
    speed.setBackendPreference(settings.gpuRequested ? Boss3ComputeBackend::Gpu
                                                     : Boss3ComputeBackend::Automatic);
    registry.addRecommendedCatalog();
    if (!registry.load(root.getChildFile("model-registry.json"), error)) return false;
    registry.addRecommendedCatalog();
    return registry.save(root.getChildFile("model-registry.json"), error);
}
bool Boss3Core::updateConfig(const Boss3Config& candidate, juce::String& error) {
    error.clear();
    auto validated = candidate;
    if (!validated.validate(error))
        return false;
    if (!validated.stagingDirectory.createDirectory().wasOk()
        && !validated.stagingDirectory.isDirectory()) {
        error = "BOSS-3 staging directory could not be created.";
        return false;
    }

    const auto previous = settings;
    settings = validated;
    if (!saveSettings(error)) {
        settings = previous;
        return false;
    }

    int requestedWorkers = settings.maximumCpuWorkers;
    if (requestedWorkers <= 0)
        requestedWorkers = settings.researchMode == Boss3ResearchMode::Ultra
            ? static_cast<int>(profile.recommendedCpuWorkers)
            : juce::jmax(1, static_cast<int>(profile.recommendedCpuWorkers) / 2);
    speed.configure(profile, requestedWorkers);
    speed.setBackendPreference(settings.gpuRequested ? Boss3ComputeBackend::Gpu
                                                     : Boss3ComputeBackend::Automatic);
    return true;
}

bool Boss3Core::persistModels(juce::String& error) const {
    return registry.save(root.getChildFile("model-registry.json"), error);
}

juce::String Boss3Core::statusSummary() const {
    return "PRO VIDYA Core ready. Mode: " + juce::String(settings.researchMode == Boss3ResearchMode::Ultra ? "ULTRA" : "BALANCED")
        + "; confidence threshold: " + juce::String(settings.confidenceThreshold * 100.0, 0) + "%"
        + "; offline-first: " + juce::String(settings.offlineFirst ? "yes" : "no")
        + "; network model downloads: " + juce::String(settings.allowNetworkModelDownloads ? "explicitly enabled" : "disabled")
        + "; max input: " + juce::String(settings.maximumInputBytes / (1024 * 1024)) + " MiB"
        + "; CPU workers: " + juce::String(speed.maximumWorkers())
        + "; model catalog entries: " + juce::String(registry.all().size())
        + ". " + profile.summary()
        + ". GPU preference is not a promise of GPU execution; no GPU runtime is linked yet.";
}
}
