#pragma once
#include "../Office/Future/OfficeRuntime.h"
#include "../Core/ConfigService.h"
#include <array>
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
        bool enabled = true;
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
    int totalSlotCount() const noexcept;
    int compositionTrackCount() const noexcept;
    static PadLayer layerForPadIndex(int padIndex) noexcept;
    bool selectPercussionPad(int padIndex) noexcept;
    int selectedPercussionPad() const noexcept { return selectedPad; }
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
    bool setTrackNotes(int trackId, const std::vector<NoteEvent>& notes);
    bool rejectResult(const juce::String& taskId, const juce::String& reason);
    bool undoTrack(int trackId);
    int historyDepth(int trackId) const noexcept;
    juce::String requestPercussionWork(Operation operation, const juce::String& additionalInstructions = {});
    bool applyApprovedPercussionResult(const juce::String& taskId, const std::array<Pad, percussionPadCount>& proposedPads);
    bool undoPercussion();
    int percussionHistoryDepth() const noexcept { return static_cast<int>(percussionHistory.size()); }
    const std::vector<WorkRequest>& pendingRequests() const noexcept { return requests; }

    bool setExternalMidiReference(const juce::File& midiFile);
    void useVocalMainMelodyReference() noexcept;
    ReferenceMode referenceMode() const noexcept { return reference; }
    juce::String referenceDescription() const;

    const Pad& getPercussionPad(int padIndex) const noexcept;
    bool setPercussionPad(int padIndex, const Pad& pad) noexcept;
    bool setPercussionPadLock(int padIndex, bool locked) noexcept;
    int percussionTrackId() const noexcept { return 0; }

    void saveToConfig(ConfigService& config) const;
    bool loadFromConfig(const ConfigService& config);

private:
    bool isValidTrack(int trackId) const noexcept;
    void pushHistory(int trackId);
    void pushPercussionHistory();
    static bool validateNotes(const std::vector<NoteEvent>& notes) noexcept;

    office::Boss2IntelligentCore& boss2;
    std::array<Track, maximumTracks> tracks {};
    std::array<Pad, percussionPadCount> pads {};
    std::vector<std::array<Pad, percussionPadCount>> percussionHistory;
    int selectedPad = 0;
    std::array<std::vector<Track>, maximumTracks> history;
    std::vector<WorkRequest> requests;
    ReferenceMode reference = ReferenceMode::VocalMainMelody;
    juce::String externalMidiPath;
};
}
