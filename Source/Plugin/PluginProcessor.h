#pragma once
#include <JuceHeader.h>
#include "../Core/ModuleRegistry.h"
#include "../Core/ConfigService.h"
#include "../Core/PluginState.h"
#include "../Core/Logger.h"
#include "../Core/ErrorReporter.h"
#include "../Modules/StepMidiGenerator.h"
#include "../Modules/MultiTrackArrangement.h"
#include "../MIDI/PianoRollModel.h"
#include "../Office/Future/OfficeRuntime.h"
#include "../FI/FITrackOffice.h"
#include "../FI/FIRealtimeEngine.h"
#include "../Resources/SoundLibraryFileTypes.h"
#include "../Resources/SfzPreset.h"
#include <array>
#include <atomic>
#include <cstdint>

class MadBoyPrakashAudioProcessor final : public juce::AudioProcessor, public juce::AsyncUpdater
{
public:
    MadBoyPrakashAudioProcessor();
    ~MadBoyPrakashAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MAD BOY PRAKASH - ULTIMATE STUDIO"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int index) override { return index == 0 ? "Default" : juce::String(); }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    mbp::ModuleRegistry& getModules() noexcept { return modules; }
    mbp::ConfigService& getConfig() noexcept { return config; }
    void setMidiGeneratorParameters(const mbp::StepMidiGenerator::Parameters& parameters) noexcept;
    mbp::StepMidiGenerator::Parameters getMidiGeneratorParameters() const noexcept;
    mbp::MultiTrackArrangement& getArrangement() noexcept { return arrangement; }
    mbp::PianoRollModel& getPianoRoll() noexcept { return pianoRoll; }
    mbp::fi::FITrackOffice& getFIOffice() noexcept { return *fiOffice; }
    mbp::fi::FIRealtimeEngine& getFIRealtimeEngine() noexcept { return fiRealtime; }
    mbp::office::OfficeRuntime& getOfficeRuntime() noexcept { return *officeRuntime; }
    int tickOfficeRuntime();
    bool saveOfficeRuntime();
    int getOfficeTaskCount() const noexcept;
    bool isOfficeRuntimeReady() const noexcept;
    bool loadSoundLibraryPreview(const juce::File& file, juce::String& report);
    bool loadSoundLibraryInstrument(const juce::File& file, juce::String& report);
    void setSoundLibraryInstrumentSettings(const mbp::resources::SoundLibraryInstrumentSettings& settings) noexcept;
    mbp::resources::SoundLibraryInstrumentSettings getSoundLibraryInstrumentSettings() const noexcept;
    void stopSoundLibraryPreview() noexcept;
    void publishPianoRollTrack(int track) noexcept;
    void syncPianoRollTrackRouting() noexcept;

private:
    void handleAsyncUpdate() override;
    mbp::ModuleRegistry modules;
    mbp::ConfigService config;
    mbp::PluginState state;
    mbp::StepMidiGenerator midiGenerator;
    mbp::MultiTrackArrangement arrangement; // legacy project-state reader only
    mbp::PianoRollModel pianoRoll;
    mbp::fi::FIRealtimeEngine fiRealtime;
    juce::MidiBuffer generatedMidiOutput;
    using PianoRollPlaybackNotes = std::vector<mbp::PianoRollModel::Note>;
    std::array<std::shared_ptr<const PianoRollPlaybackNotes>, mbp::PianoRollModel::trackCount> pianoRollPlayback;
    std::array<std::atomic<bool>, mbp::PianoRollModel::trackCount> pianoRollTrackActive {};
    std::array<std::atomic<bool>, mbp::PianoRollModel::trackCount> pianoRollTrackMuted {};
    std::array<std::atomic<bool>, mbp::PianoRollModel::trackCount> pianoRollTrackOutputEnabled {};
    std::array<std::atomic<bool>, mbp::PianoRollModel::trackCount> pianoRollTrackSolo {};
    std::array<std::atomic<int>, mbp::PianoRollModel::trackCount> pianoRollTrackChannel {};
    double pianoRollFreeRunPpq = 0.0;
    std::unique_ptr<mbp::office::OfficeRuntime> officeRuntime;
    std::unique_ptr<mbp::fi::FITrackOffice> fiOffice;
    struct SoundPreviewSlot { juce::AudioBuffer<float> samples; double sourceSampleRate = 0.0; };
    struct SoundInstrumentRegion
    {
        juce::AudioBuffer<float> samples;
        double sourceSampleRate = 0.0;
        int lowKey = 0;
        int highKey = 127;
        int rootKey = 60;
        int lowVelocity = 0;
        int highVelocity = 127;
        float gain = 1.0f;
        float velocityTrack = 100.0f;
        mbp::resources::SfzAmplitudeVelocityCurve amplitudeVelocityCurve =
            mbp::resources::defaultAmplitudeVelocityCurve();
        int amplitudeKeyCenter = 60;
        float amplitudeKeyTrackDb = 0.0f;
        float pitchKeyTrack = 100.0f;
        float pitchVelocityTrackCents = 0.0f;
        int exclusiveGroup = 0;
        int offBy = 0;
        float pan = 0.0f;
        float tuneCents = 0.0f;
        float transposeSemitones = 0.0f;
        float delaySeconds = -1.0f;
        float attackSeconds = -1.0f;
        float holdSeconds = -1.0f;
        float decaySeconds = -1.0f;
        float sustainLevel = -1.0f;
        float releaseSeconds = -1.0f;
        int sampleStart = 0;
        int sampleEnd = -1;
        int loopStart = -1;
        int loopEnd = -1;
        bool loopContinuous = false;
        bool loopSustain = false;
        bool oneShot = false;
    };
    struct SoundInstrumentVoice
    {
        bool active = false;
        bool keyDown = false;
        bool sustainHeld = false;
        bool sostenutoHeld = false;
        int midiNote = -1;
        int midiChannel = 1;
        std::uint64_t startOrder = 0;
        std::uint64_t noteGroupId = 0;
        int regionIndex = -1;
        float velocity = 0.0f;
        int exclusiveGroup = 0;
        double position = 0.0;
        double baseStep = 1.0;
        double step = 1.0;
        double modulationPhase = 0.0;
        int sampleEnd = 0;
        int loopStart = 0;
        int loopEnd = 0;
        bool loopContinuous = false;
        bool loopSustain = false;
        bool oneShot = false;
        int delaySamplesRemaining = 0;
        int delaySamplesTotal = 0;
        int attackSamplesRemaining = 0;
        int attackSamplesTotal = 0;
        int holdSamplesRemaining = 0;
        int holdSamplesTotal = 0;
        int decaySamplesRemaining = 0;
        int decaySamplesTotal = 0;
        float sustainLevel = 1.0f;
        float envelopeLevel = 0.0f;
        int releaseSamples = 0;
        int releaseSamplesTotal = 0;
        float releaseStartLevel = 0.0f;
    };
    std::array<SoundInstrumentVoice, 16> soundInstrumentVoices {};
    std::array<bool, 16> soundInstrumentSustainPedalDown {};
    std::array<bool, 16> soundInstrumentSostenutoPedalDown {};
    std::array<int, 16> soundInstrumentChannelVolume = [] { std::array<int, 16> values {}; values.fill(127); return values; }();
    std::array<int, 16> soundInstrumentChannelExpression = [] { std::array<int, 16> values {}; values.fill(127); return values; }();
    std::array<int, 16> soundInstrumentModulationWheel {};
    std::array<int, 16> soundInstrumentPitchWheel = [] { std::array<int, 16> values {}; values.fill(8192); return values; }();
    std::array<int, 16> soundInstrumentPitchBendSemitones = [] { std::array<int, 16> values {}; values.fill(2); return values; }();
    std::array<int, 16> soundInstrumentPitchBendCents {};
    std::array<int, 16> soundInstrumentRpnMsb = [] { std::array<int, 16> values {}; values.fill(127); return values; }();
    std::array<int, 16> soundInstrumentRpnLsb = [] { std::array<int, 16> values {}; values.fill(127); return values; }();
    static constexpr int maximumSoundInstrumentRegions = 32;
    std::array<SoundInstrumentRegion, maximumSoundInstrumentRegions> soundInstrumentRegions;
    std::atomic<int> soundInstrumentRegionCount { 0 };
    std::atomic<int> soundInstrumentBankReaders { 0 };
    std::atomic<int> soundInstrumentRootNote { 60 };
    std::atomic<float> soundInstrumentGain { 0.22f };
    std::atomic<int> soundInstrumentAttackMs { 5 };
    std::atomic<int> soundInstrumentReleaseMs { 80 };
    std::atomic<bool> soundLibraryInstrumentMode { false };
    // Exposed to the DAW as a real automatable VST3 parameter.
    juce::AudioParameterFloat* masterOutputGainParameter = nullptr;
    std::uint64_t soundInstrumentGeneration = 0;
    std::uint64_t soundInstrumentVoiceOrder = 0;
    std::uint64_t soundInstrumentNoteGroupOrder = 0;
    juce::CriticalSection soundInstrumentStateLock;
    juce::String loadedSoundInstrumentPath;
    juce::String pendingSoundInstrumentPath;
    juce::int64 pendingSoundInstrumentExpectedBytes = -1;
    juce::int64 pendingSoundInstrumentExpectedModifiedMs = -1;
    bool hasPendingSoundInstrumentRestore = false;
    juce::AudioFormatManager previewFormats;
    std::array<SoundPreviewSlot, 2> previewSlots;
    std::array<std::atomic<int>, 2> previewReaders {};
    std::atomic<int> activePreviewSlot { -1 };
    std::atomic<std::uint64_t> previewGeneration { 0 };
    std::uint64_t audioPreviewGeneration = 0;
    double previewPosition = 0.0;
    void renderSoundLibraryPreview(juce::AudioBuffer<float>& output) noexcept;
    void renderSoundLibraryInstrument(juce::AudioBuffer<float>& output, const juce::MidiBuffer& midi) noexcept;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MadBoyPrakashAudioProcessor)
};
