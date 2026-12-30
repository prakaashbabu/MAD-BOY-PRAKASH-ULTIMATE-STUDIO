#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <thread>

namespace mbp::office {
enum class Boss3ComputeBackend { Cpu, Gpu, Automatic };
enum class Boss3ResearchMode { Balanced = 0, Ultra = 1 };
enum class Boss3ModelState { CatalogOnly, AvailableLocally, Disabled, LicenseUnverified };

struct Boss3HardwareProfile {
    unsigned int logicalCpuCores = 1;
    unsigned int recommendedCpuWorkers = 1;
    juce::int64 memoryMegabytes = 0;
    bool gpuRuntimeAvailable = false;
    juce::String gpuBackend = "not configured";
    juce::String summary() const;
};

class Boss3HardwareProbe {
public:
    virtual ~Boss3HardwareProbe() = default;
    virtual Boss3HardwareProfile detect() const = 0;
};

class Boss3SystemHardwareProbe final : public Boss3HardwareProbe {
public:
    Boss3HardwareProfile detect() const override;
};

struct Boss3ModelDescriptor {
    juce::String modelId;
    juce::String family;
    juce::String purpose;
    juce::String version;
    juce::String licenseId;
    juce::String weightsPath;
    juce::int64 expectedMemoryMegabytes = 0;
    Boss3ModelState state = Boss3ModelState::CatalogOnly;
    bool enabled = false;
};

class Boss3ModelRegistry {
public:
    bool registerModel(const Boss3ModelDescriptor& descriptor, juce::String& error);
    bool setLocalWeights(const juce::String& modelId, const juce::File& weights,
                         const juce::String& verifiedLicenseId, juce::String& error);
    const Boss3ModelDescriptor* find(const juce::String& modelId) const noexcept;
    juce::Array<Boss3ModelDescriptor> all() const;
    bool save(const juce::File& destination, juce::String& error) const;
    bool load(const juce::File& source, juce::String& error);
    void addRecommendedCatalog();
private:
    juce::Array<Boss3ModelDescriptor> models;
};

struct Boss3Config {
    juce::int64 maximumInputBytes = 400LL * 1024LL * 1024LL;
    Boss3ResearchMode researchMode = Boss3ResearchMode::Ultra;
    double confidenceThreshold = 0.85;
    int maximumCpuWorkers = 0; // zero means automatic
    int minimumFreeWorkers = 1;
    bool offlineFirst = true;
    bool gpuRequested = false;
    bool allowNetworkModelDownloads = false;
    juce::String whisperModelPath; // Optional local whisper.cpp model; empty means not selected.
    juce::File stagingDirectory;
    bool validate(juce::String& error) const;
};

class Boss3SpeedController {
public:
    void configure(const Boss3HardwareProfile& profile, int requestedMaximumWorkers);
    void setBackendPreference(Boss3ComputeBackend preference) noexcept;
    Boss3ComputeBackend selectedBackend() const noexcept;
    int workerCountForTask(int requestedWorkers, bool memoryHeavy) const noexcept;
    int maximumWorkers() const noexcept { return maximumWorkerCount; }
private:
    Boss3HardwareProfile hardware;
    int maximumWorkerCount = 1;
    Boss3ComputeBackend preference = Boss3ComputeBackend::Automatic;
};

class Boss3Core {
public:
    explicit Boss3Core(juce::File dataRoot);
    bool initialise(juce::String& error);
    // Atomically validate, persist and activate a complete settings snapshot.
    bool updateConfig(const Boss3Config& candidate, juce::String& error);
    const Boss3Config& config() const noexcept { return settings; }
    Boss3Config& config() noexcept { return settings; }
    const Boss3HardwareProfile& hardware() const noexcept { return profile; }
    bool persistModels(juce::String& error) const;
    Boss3ModelRegistry& models() noexcept { return registry; }
    const Boss3ModelRegistry& models() const noexcept { return registry; }
    Boss3SpeedController& speedController() noexcept { return speed; }
    juce::String statusSummary() const;
private:
    bool loadSettings(juce::String& error);
    bool saveSettings(juce::String& error) const;
    juce::File root;
    Boss3Config settings;
    Boss3HardwareProfile profile;
    Boss3ModelRegistry registry;
    Boss3SpeedController speed;
};
}
