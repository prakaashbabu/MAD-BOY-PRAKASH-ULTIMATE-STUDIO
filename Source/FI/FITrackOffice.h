#pragma once
#include "../Core/ConfigService.h"
#include "FINoteSnapshot.h"
#include <array>
#include <vector>

namespace mbp::office { class Boss2IntelligentCore; }

namespace mbp::fi
{
class FITrackOffice
{
public:
    static constexpr int maximumTracks = 20;
    static constexpr int percussionPadCount = 40;
    static constexpr int maximumHistory = 32;
    static constexpr int sectionCount = 8;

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
    bool setActiveSection(int section);
    int getActiveSection() const noexcept { return activeSection; }
    FINoteSnapshot& noteSnapshot() noexcept { return noteSnapshotPublisher; }
    const FINoteSnapshot& noteSnapshot() const noexcept { return noteSnapshotPublisher; }
    int activeTrackCount() const noexcept;
    int compositionTrackCount() const noexcept { return activeTrackCount(); }
    int externalReferenceSlotCount() const noexcept { return reference == ReferenceMode::ExternalMidi ? 1 : 0; }
    int totalUsedSlots() const noexcept { return compositionTrackCount() + externalReferenceSlotCount(); }
    int availableCompositionTrackCapacity() const noexcept { return maximumTracks - externalReferenceSlotCount(); }
    // Apply a complete role/count plan only after BOSS-2 approves the associated BOSS-1 task.
    // The operation is atomic: invalid plans or locked tracks leave the current project unchanged.
    bool applyApprovedCompositionPlan(const juce::String& approvedTaskId,
                                      const std::vector<juce::String>& trackRoles);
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
    bool applyApprovedComposerReport(const juce::String& taskId);
    bool applyApprovedArrangementReport(const juce::String& taskId);
    bool approveAndApplyComposerResult(const juce::String& taskId, const juce::String& reviewNote);
    bool exportTrackMidiFile(int trackId, const juce::File& destination) const;
    bool exportAllTracksMidiFile(const juce::File& destination) const;
    // Writes one independently importable Standard MIDI file per active FI slot,
    // plus a separate percussion file when any pad is enabled. Never overwrites.
    bool exportAllTracksAsMidiFiles(const juce::File& destinationDirectory) const;
    bool rejectResult(const juce::String& taskId, const juce::String& reason);
    bool undoTrack(int trackId);
    int historyDepth(int trackId) const noexcept;
    const std::vector<WorkRequest>& pendingRequests() const noexcept { return requests; }

    bool setExternalMidiReference(const juce::File& midiFile);
    int externalMidiTrackCount() const noexcept;
    // Imports one source MIDI track into a composition slot as beat-based FI notes.
    bool importExternalMidiToTrack(int targetTrackId, int sourceMidiTrack = 0, bool replaceExisting = true, int sourceMidiChannel = 0);
    // Imports every note-bearing source track into a separate free FI slot as one rollback-safe batch.
    bool importExternalMidiTracks(std::vector<int>& importedTrackIds, juce::String& report);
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
    bool publishTrackSnapshot(int trackId) noexcept;
    void pushHistory(int trackId);
    static bool validateNotes(const std::vector<NoteEvent>& notes) noexcept;

    office::Boss2IntelligentCore& boss2;
    FINoteSnapshot noteSnapshotPublisher;
    std::array<Track, maximumTracks> tracks {};
    std::array<Pad, percussionPadCount> pads {};
    std::array<std::array<std::vector<Track>, maximumTracks>, sectionCount> history;
    std::array<std::array<std::vector<NoteEvent>, maximumTracks>, sectionCount> sectionNotes;
    std::array<bool, sectionCount> sectionInitialized {};
    int activeSection = 0;
    void storeActiveSectionNotes();
    std::vector<WorkRequest> requests;
    // Approved BOSS-1 results are single-use; retain their IDs with the project.
    std::vector<juce::String> consumedApprovalTaskIds;
    ReferenceMode reference = ReferenceMode::VocalMainMelody;
    juce::String externalMidiPath;
};
}
