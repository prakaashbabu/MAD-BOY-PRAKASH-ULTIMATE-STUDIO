#pragma once
#include "../Office/Future/OfficeRuntime.h"
#include "../Core/ConfigService.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace mbp::fi
{
class FITrackOffice
{
public:
    static constexpr int maximumTracks = 20;
    static constexpr int percussionPadCount = 40;
    static constexpr int maximumHistory = 32;

    enum class Operation { Recreate, Regenerate };
    enum class ReferenceMode { None, ExternalMidi, VocalMainMelody };
    enum class PadLayer { Low, Mid, High, FX };

    struct NoteEvent
    {
        int note = 60;
        int velocity = 96;
        double startBeat = 0.0;
        double lengthBeats = 1.0;
    };

    struct ReferenceAlignmentResult
    {
        bool valid = false;
        int comparedEvents = 0;
        double contourSimilarity = 0.0;
        double rhythmSimilarity = 0.0;
        double overallSimilarity = 0.0;
        juce::String summary() const;
    };

    struct Track
    {
        int id = -1;
        juce::String name;
        juce::String instrumentLabel;
        int midiChannel = 1;
        bool active = false;
        bool percussion = false;
        bool muted = false;
        bool solo = false;
        bool locked = false;
        float volume = 0.8f;
        float pan = 0.0f;
        std::vector<NoteEvent> notes;
    };

    struct Pad
    {
        bool enabled = false;
        bool locked = false;
        int velocity = 96;
        std::uint16_t stepMask = 0x1111;
        PadLayer layer = PadLayer::Mid;
    };

    struct WorkRequest
    {
        juce::String taskId;
        int trackId = -1;
        Operation operation = Operation::Regenerate;
    };

    explicit FITrackOffice(office::Boss2IntelligentCore& boss2);

    const Track& getTrack(int trackId) const noexcept;
    int activeTrackCount() const noexcept;
    int compositionTrackCount() const noexcept { return activeTrackCount(); }
    double tempoBpm() const noexcept { return tempoBpmValue.load(std::memory_order_relaxed); }
    void setTempoBpm(double bpm) noexcept;
    void generateMidi(juce::MidiBuffer& midi, int numSamples, double sampleRate,
                      double hostBpm, bool isPlaying, bool hasHostPpq, double hostPpq);
    int externalReferenceSlotCount() const noexcept { return reference == ReferenceMode::ExternalMidi ? 1 : 0; }
    int totalUsedSlots() const noexcept { return compositionTrackCount() + externalReferenceSlotCount(); }
    int availableCompositionTrackCapacity() const noexcept { return maximumTracks - externalReferenceSlotCount(); }
    int createTrack(const juce::String& name, int midiChannel = 1);
    int duplicateTrack(int trackId);
    bool replaceTrack(int targetTrackId, int sourceTrackId);
    bool setTrackMute(int trackId, bool value) noexcept;
    bool setTrackSolo(int trackId, bool value) noexcept;
    bool setTrackLock(int trackId, bool value) noexcept;
    bool setTrackRouting(int trackId, int midiChannel, const juce::String& instrumentLabel);
    bool setTrackVolumePan(int trackId, float volume, float pan) noexcept;

    juce::String requestTrackWork(int trackId, Operation operation,
                                  const juce::String& additionalInstructions = {});
    bool applyApprovedResult(const juce::String& taskId, const std::vector<NoteEvent>& notes);
    int syncApprovedResults();
    bool rejectResult(const juce::String& taskId, const juce::String& reason);
    bool setTrackNotes(int trackId, const std::vector<NoteEvent>& notes);
    bool undoTrack(int trackId);
    bool redoTrack(int trackId);
    int historyDepth(int trackId) const noexcept;
    int redoDepth(int trackId) const noexcept;
    const std::vector<WorkRequest>& pendingRequests() const noexcept { return requests; }

    bool setExternalMidiReference(const juce::File& midiFile);
    bool readExternalReferenceNotes(std::vector<NoteEvent>& notes, double& tempoBpm, juce::String& error) const;
    static ReferenceAlignmentResult compareNoteSequences(const std::vector<NoteEvent>& candidate,
                                                           const std::vector<NoteEvent>& reference);
    static bool alignPhraseTimingToReference(std::vector<NoteEvent>& candidate,
                                             const std::vector<NoteEvent>& reference,
                                             double strength = 0.65);
    void useVocalMainMelodyReference() noexcept;
    ReferenceMode referenceMode() const noexcept { return reference; }
    juce::String referenceDescription() const;

    const Pad& getPercussionPad(int padIndex) const noexcept;
    bool setPercussionPad(int padIndex, const Pad& pad) noexcept;
    bool setPercussionPadLock(int padIndex, bool locked) noexcept;
    int percussionTrackId() const noexcept { return -1; } // Percussion is pad-only and never consumes a composition slot.

    void saveToConfig(ConfigService& config) const;
    bool loadFromConfig(const ConfigService& config);

private:
    bool isValidTrack(int trackId) const noexcept;
    void pushHistory(int trackId);
    static bool validateNotes(const std::vector<NoteEvent>& notes) noexcept;
    struct RenderNote { int note = 60, velocity = 96, channel = 1; double startBeat = 0.0, endBeat = 1.0; };
    struct RenderState { std::vector<RenderNote> notes; std::array<Pad, percussionPadCount> pads {}; std::array<bool, 16> usedChannels {}; };
    void publishRenderState() noexcept;

    office::Boss2IntelligentCore& boss2;
    std::array<Track, maximumTracks> tracks {};
    std::array<Pad, percussionPadCount> pads {};
    std::array<std::vector<Track>, maximumTracks> history;
    std::array<std::vector<Track>, maximumTracks> redoHistory;
    std::vector<WorkRequest> requests;
    ReferenceMode reference = ReferenceMode::VocalMainMelody;
    juce::String externalMidiPath;
    std::atomic<double> tempoBpmValue { 100.0 };
    std::shared_ptr<const RenderState> renderState;
    std::shared_ptr<const RenderState> audioRenderState;
    double freeRunPpq = 0.0, lastBlockEndPpq = 0.0;
    bool wasPlaying = false, hasLastPpq = false;
};
}
