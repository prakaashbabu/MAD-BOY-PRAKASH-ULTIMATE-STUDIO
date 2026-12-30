#include "FIRealtimeEngine.h"
#include <cmath>
#include <algorithm>
#include <new>
namespace mbp::fi
{
namespace
{
const std::array<const char*, FIRealtimeEngine::sectionCount> sectionNames {
    "Intro", "Verse A", "Pre-Chorus", "Chorus", "Verse B", "Bridge", "Final Chorus", "Outro"
};
}
FIRealtimeEngine::FIRealtimeEngine() noexcept
    : voiceOwnership(new (std::nothrow) FIMidiVoiceOwnership()),
      destinationTrackOwnership(new (std::nothrow) TrackDestinationLedgers()),
      destinationPercussionOwnership(new (std::nothrow) FIMidiDestinationVoiceOwnership<40>()),
      voiceEvents(new (std::nothrow) VoiceEvent[maximumVoiceEvents])
{
    pendingNoteOffs.reset(new (std::nothrow) PendingNoteOff[maximumPendingNoteOffs]);
    static constexpr std::array<std::uint16_t,8> legacyMasks {0x1111,0x2222,0x4444,0x0f0f,0x5555,0x3333,0x8888,0x00ff};
    for(int i=0;i<maximumTracks;++i){auto p=tracks[(size_t)i].generator.getParameters();p.midiChannel=(i%16)+1;p.enabled=true;p.rootNote=i==0?36:60;p.stepMask=i<8?legacyMasks[(size_t)i]:0x1111;tracks[(size_t)i].generator.setParameters(p);}
    for (int section=0; section<sectionCount; ++section)
        for (int track=0; track<maximumTracks; ++track) {
            const auto base=tracks[(size_t)track].generator.getParameters().stepMask;
            const auto shift=static_cast<unsigned int>((section*2)&15);
            sectionMasks[(size_t)section][(size_t)track]=shift==0?base:static_cast<std::uint16_t>((base<<shift)|(base>>(16u-shift)));
        }
    for (int i=0; i<40; ++i) {
        auto p=percussionPads[(size_t)i].generator.getParameters();
        p.midiChannel=10; p.rootNote=36+i; p.fixedPitch=true; p.velocity=96; p.stepMask=static_cast<std::uint16_t>(1u<<(i%16));
        p.enabled=false; percussionPads[(size_t)i].enabled.store(false); percussionPads[(size_t)i].generator.setParameters(p);
    }
}
void FIRealtimeEngine::prepare(double rate) noexcept
{
    sampleRateHz = std::isfinite(rate) && rate > 0.0 ? rate : 44100.0;
    if (voiceOwnership) voiceOwnership->reset();
    resetDestinationVoiceOwnership();
    outputMode = OutputMode::Unset;
    for (auto& t : tracks) t.generator.prepare(sampleRateHz);
    for (auto& p : percussionPads) p.generator.prepare(sampleRateHz);
    pendingNoteOffCount = 0;
    voiceEventCount = 0;
    voiceEventOverflow = false;
    generatorScratch.clear();
    internalBeatPosition = 0.0;
    havePreviousBlock = false;
    wasPlaying = false;
    sectionPpqOrigin = 0.0;
    sectionPpqOriginInitialised = false;
    pendingSectionOriginReset.store(false, std::memory_order_release);
}
void FIRealtimeEngine::setHostTransport(bool available,bool playing,double bpm,double ppq,bool ppqAvailable) noexcept
{
    hostPlaying = !available || playing;
    hostBpm = std::isfinite(bpm) && bpm > 0.0 ? bpm : 0.0;
    hostPpq = std::isfinite(ppq) ? ppq : 0.0;
    hostPpqAvailable = available && ppqAvailable && std::isfinite(ppq);
    for (auto& t : tracks) t.generator.setHostTransport(available,playing,bpm,ppq,ppqAvailable);
    for (auto& pad : percussionPads) pad.generator.setHostTransport(available,playing,bpm,ppq,ppqAvailable);
}
void FIRealtimeEngine::setTrack(int i,const StepMidiGenerator::Parameters& p,bool active,bool muted,bool solo,float volume,float pan) noexcept
{
 if(i<0||i>=maximumTracks)return;
 auto& t=tracks[(size_t)i];
 auto safe=p;
 safe.midiChannel=juce::jlimit(1,16,p.midiChannel);
 const auto previous=t.generator.getParameters();
 const bool wasActive=t.active.load(std::memory_order_relaxed);
 // A channel change or reactivation needs fresh volume/pan CCs on the destination channel.
 if(previous.midiChannel!=safe.midiChannel || (!wasActive && active))
 {
  t.lastVolumeCC.store(-1,std::memory_order_relaxed);
  t.lastPanCC.store(-1,std::memory_order_relaxed);
 }
 t.generator.setParameters(safe);
 sectionMasks[(size_t)activeSection][(size_t)i]=safe.stepMask;
 t.muted.store(muted,std::memory_order_relaxed);
 t.solo.store(solo,std::memory_order_relaxed);
 t.volume.store(juce::jlimit(0.0f,1.0f,volume),std::memory_order_relaxed);
 t.pan.store(juce::jlimit(-1.0f,1.0f,pan),std::memory_order_relaxed);
 t.active.store(active,std::memory_order_relaxed);
}
StepMidiGenerator::Parameters FIRealtimeEngine::getParameters(int i) const noexcept { return i>=0&&i<maximumTracks?tracks[(size_t)i].generator.getParameters():StepMidiGenerator::Parameters{}; }
StepMidiGenerator::Parameters FIRealtimeEngine::getPadParameters(int i) const noexcept { return i>=0&&i<40?percussionPads[(size_t)i].generator.getParameters():StepMidiGenerator::Parameters{}; }
void FIRealtimeEngine::setPad(int index,bool enabled,bool muted,bool locked,int velocity,std::uint16_t mask) noexcept
{
 if(index<0||index>=40)return;
 auto& pad=percussionPads[(size_t)index];
 // A locked pad accepts only the explicit unlock transition; edits are rejected while it remains locked.
 if(pad.locked.load(std::memory_order_acquire) && locked)return;
 pad.locked.store(locked,std::memory_order_release);
 pad.enabled.store(enabled,std::memory_order_relaxed);
 pad.muted.store(muted,std::memory_order_relaxed);
 pad.velocity.store(juce::jlimit(1,127,velocity),std::memory_order_relaxed);
 pad.stepMask.store(mask,std::memory_order_relaxed);
 auto p=pad.generator.getParameters();p.enabled=true;p.velocity=juce::jlimit(1,127,velocity);p.stepMask=mask;p.rootNote=36+index;p.fixedPitch=true;p.midiChannel=10;pad.generator.setParameters(p);
}
void FIRealtimeEngine::queueVoiceEvent(std::size_t owner, bool isNoteOn, int channel, int pitch, int velocity, int sampleOffset) noexcept
{
    if (voiceEvents == nullptr || voiceEventCount >= maximumVoiceEvents) { voiceEventOverflow = true; return; }
    voiceEvents[voiceEventCount++] = { owner, channel, pitch, velocity, sampleOffset, nextVoiceEventOrder++, isNoteOn };
}

void FIRealtimeEngine::collectGeneratorEvents(std::size_t owner)
{
    juce::MidiBuffer::Iterator it(generatorScratch);
    juce::MidiMessage message; int sampleOffset = 0;
    while (it.getNextEvent(message, sampleOffset))
    {
        if (message.isNoteOn()) queueVoiceEvent(owner, true, message.getChannel(), message.getNoteNumber(), message.getVelocity(), sampleOffset);
        else if (message.isNoteOff()) queueVoiceEvent(owner, false, message.getChannel(), message.getNoteNumber(), 0, sampleOffset);
    }
}

void FIRealtimeEngine::resetDestinationVoiceOwnership() noexcept
{
    if (destinationTrackOwnership != nullptr)
        for (auto& ledger : *destinationTrackOwnership)
            ledger.reset();
    if (destinationPercussionOwnership != nullptr)
        destinationPercussionOwnership->reset();
}

void FIRealtimeEngine::flushOwnedVoiceEventsByDestination(
    std::array<juce::MidiBuffer, maximumTracks>& trackOutputs,
    juce::MidiBuffer& percussionOutput)
{
    const auto silenceAllDestinations = [&]
    {
        for (auto& output : trackOutputs)
            for (int channel = 1; channel <= 16; ++channel)
                output.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
        for (int channel = 1; channel <= 16; ++channel)
            percussionOutput.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
    };

    if (voiceEventOverflow || voiceEvents == nullptr
        || destinationTrackOwnership == nullptr
        || destinationPercussionOwnership == nullptr)
    {
        silenceAllDestinations();
        resetDestinationVoiceOwnership();
        voiceEventCount = 0;
        return;
    }

    std::sort(voiceEvents.get(), voiceEvents.get() + voiceEventCount,
        [](const VoiceEvent& a, const VoiceEvent& b)
        {
            if (a.sampleOffset != b.sampleOffset) return a.sampleOffset < b.sampleOffset;
            if (a.noteOn != b.noteOn) return !a.noteOn;
            return a.order < b.order;
        });

    for (std::size_t i = 0; i < voiceEventCount; ++i)
    {
        const auto& event = voiceEvents[i];
        FIMidiDestinationVoiceOwnership<2>* trackLedger = nullptr;
        FIMidiDestinationVoiceOwnership<40>* padLedger = nullptr;
        juce::MidiBuffer* output = nullptr;
        std::size_t localOwner = 0;

        if (event.owner < FIMidiVoiceOwnership::trackOwnerCount)
        {
            const auto track = event.owner;
            trackLedger = &(*destinationTrackOwnership)[track];
            output = &trackOutputs[track];
            localOwner = 0; // Snapshot owner for this composition slot.
        }
        else if (event.owner < FIMidiVoiceOwnership::padOwnerBase)
        {
            const auto track = event.owner - FIMidiVoiceOwnership::stepOwnerBase;
            if (track >= maximumTracks)
            {
                voiceEventOverflow = true;
                break;
            }
            trackLedger = &(*destinationTrackOwnership)[track];
            output = &trackOutputs[track];
            localOwner = 1; // Step-generator owner for this composition slot.
        }
        else if (event.owner < FIMidiVoiceOwnership::ownerCount)
        {
            padLedger = destinationPercussionOwnership.get();
            output = &percussionOutput;
            localOwner = event.owner - FIMidiVoiceOwnership::padOwnerBase;
        }
        else
        {
            voiceEventOverflow = true;
            break;
        }

        if (event.noteOn)
        {
            const bool shouldEmit = trackLedger != nullptr
                ? trackLedger->noteOn(localOwner, event.channel, event.pitch)
                : padLedger != nullptr && padLedger->noteOn(localOwner, event.channel, event.pitch);
            if (shouldEmit && output != nullptr)
                output->addEvent(juce::MidiMessage::noteOn(event.channel, event.pitch,
                    static_cast<juce::uint8>(event.velocity)), event.sampleOffset);
        }
        else
        {
            const bool shouldEmit = trackLedger != nullptr
                ? trackLedger->noteOff(localOwner, event.channel, event.pitch)
                : padLedger != nullptr && padLedger->noteOff(localOwner, event.channel, event.pitch);
            if (shouldEmit && output != nullptr)
                output->addEvent(juce::MidiMessage::noteOff(event.channel, event.pitch), event.sampleOffset);
        }
    }

    if (voiceEventOverflow)
    {
        silenceAllDestinations();
        resetDestinationVoiceOwnership();
    }
    voiceEventCount = 0;
}

void FIRealtimeEngine::flushOwnedVoiceEvents(juce::MidiBuffer& output)
{
    if (voiceEventOverflow || voiceOwnership == nullptr || voiceEvents == nullptr)
    {
        // Fail safe on pathological blocks: silence all MIDI channels rather than leave a ledger voice stuck.
        for (int channel = 1; channel <= 16; ++channel)
            output.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
        if (voiceOwnership) voiceOwnership->reset();
        voiceEventCount = 0;
        return;
    }
    std::sort(voiceEvents.get(), voiceEvents.get() + voiceEventCount,
        [](const VoiceEvent& a, const VoiceEvent& b)
        {
            if (a.sampleOffset != b.sampleOffset) return a.sampleOffset < b.sampleOffset;
            if (a.noteOn != b.noteOn) return !a.noteOn; // Note-Off before Note-On at the same sample.
            return a.order < b.order;
        });
    for (std::size_t i = 0; i < voiceEventCount; ++i)
    {
        const auto& event = voiceEvents[i];
        if (event.noteOn)
        {
            if (voiceOwnership->noteOn(event.owner, event.channel, event.pitch))
                output.addEvent(juce::MidiMessage::noteOn(event.channel, event.pitch, static_cast<juce::uint8>(event.velocity)), event.sampleOffset);
        }
        else if (voiceOwnership->noteOff(event.owner, event.channel, event.pitch))
            output.addEvent(juce::MidiMessage::noteOff(event.channel, event.pitch), event.sampleOffset);
    }
    voiceEventCount = 0;
}

void FIRealtimeEngine::generateSnapshotMidi(int samples)
{
    snapshotReadSucceeded = false;
    snapshotTrackHasNotes.fill(false);
    if (noteSnapshot == nullptr || pendingNoteOffs == nullptr || samples <= 0) return;
    int token = -1;
    const auto* snapshot = noteSnapshot->acquireRead(token);
    if (snapshot == nullptr) return;
    snapshotReadSucceeded = true;
    if (haveSnapshotGeneration && snapshot->generation != lastSnapshotGeneration)
    {
        // A note edit, project restore, or section switch replaced the immutable
        // note set. Release voices scheduled from the previous generation now,
        // rather than allowing long notes from the old section to overlap.
        for (std::size_t i = 0; i < pendingNoteOffCount; ++i)
            queueVoiceEvent(FIMidiVoiceOwnership::snapshotTrackOwner(
                static_cast<std::size_t>(pendingNoteOffs[i].track)), false,
                pendingNoteOffs[i].channel, pendingNoteOffs[i].note, 0, 0);
        pendingNoteOffCount = 0;
    }
    lastSnapshotGeneration = snapshot->generation;
    haveSnapshotGeneration = true;
    for (int i = 0; i < maximumTracks; ++i)
    {
        const auto& track = snapshot->tracks[static_cast<std::size_t>(i)];
        snapshotTrackHasNotes[static_cast<std::size_t>(i)] = track.active && track.noteCount > 0;
    }

    if (!hostPlaying)
    {
        for (std::size_t i=0; i<pendingNoteOffCount; ++i)
            queueVoiceEvent(FIMidiVoiceOwnership::snapshotTrackOwner(static_cast<std::size_t>(pendingNoteOffs[i].track)), false, pendingNoteOffs[i].channel, pendingNoteOffs[i].note, 0, 0);
        pendingNoteOffCount=0; wasPlaying=false; havePreviousBlock=false;
        if (hostPpqAvailable) internalBeatPosition=hostPpq;
        noteSnapshot->releaseRead(token);
        return;
    }

    double bpm=hostBpm>0.0?hostBpm:tracks[0].generator.getParameters().tempoBpm;
    bpm=juce::jlimit(30.0,300.0,bpm);
    const double beatPerSample=bpm/(60.0*sampleRateHz);
    const double start=hostPpqAvailable?hostPpq:internalBeatPosition;
    // Resolve section-local note positions against the current host timeline.
    // The reset is consumed only on the audio thread, avoiding a UI/audio data race.
    const bool requestedSectionReset =
        pendingSectionOriginReset.exchange(false, std::memory_order_acq_rel);
    const bool rewoundBeforeSection = sectionPpqOriginInitialised
        && start + 0.0005 < sectionPpqOrigin;
    if (!sectionPpqOriginInitialised || rewoundBeforeSection || requestedSectionReset)
    {
        sectionPpqOrigin = start;
        sectionPpqOriginInitialised = true;
    }
    const double end=start+beatPerSample*static_cast<double>(samples);
    const bool seek=havePreviousBlock && std::abs(start-expectedNextBeat)>juce::jmax(beatPerSample*4.0, 0.0005);
    const bool starting=!wasPlaying||seek;

    bool solo=false;
    for(const auto& track:snapshot->tracks)
        solo=solo||(track.active&&track.solo&&!track.muted);

    if(starting)
    {
        for(std::size_t i=0;i<pendingNoteOffCount;++i)
            queueVoiceEvent(FIMidiVoiceOwnership::snapshotTrackOwner(static_cast<std::size_t>(pendingNoteOffs[i].track)), false, pendingNoteOffs[i].channel, pendingNoteOffs[i].note, 0, 0);
        pendingNoteOffCount=0;
    }

    std::size_t keep=0;
    for(std::size_t i=0;i<pendingNoteOffCount;++i)
    {
        const auto item=pendingNoteOffs[i];
        const bool trackSuppressed=item.track<0||item.track>=maximumTracks
            ||!snapshot->tracks[static_cast<std::size_t>(item.track)].active
            ||snapshot->tracks[static_cast<std::size_t>(item.track)].muted
            ||(solo&&!snapshot->tracks[static_cast<std::size_t>(item.track)].solo);
        if(trackSuppressed||item.beat<end)
        {
            const int offset=trackSuppressed?0:
                juce::jlimit(0,samples-1,static_cast<int>(std::llround((item.beat-start)/beatPerSample)));
            queueVoiceEvent(FIMidiVoiceOwnership::snapshotTrackOwner(static_cast<std::size_t>(item.track)), false, item.channel, item.note, 0, offset);
        }
        else pendingNoteOffs[keep++]=item;
    }
    pendingNoteOffCount=keep;
    for (int trackIndex = 0; trackIndex < maximumTracks; ++trackIndex)
    {
        const auto& track = snapshot->tracks[static_cast<std::size_t>(trackIndex)];
        if (!track.active || track.muted || (solo && !track.solo)) continue;
        for (std::size_t n = 0; n < track.noteCount; ++n)
        {
            const auto& note = track.notes[n];
            const double noteStartBeat = sectionPpqOrigin + note.startBeat;
            const double offBeat = noteStartBeat + note.lengthBeats;
            const bool startsHere = noteStartBeat >= start && noteStartBeat < end;
            const bool overlapsStart = starting && noteStartBeat < start && offBeat > start;
            if (!startsHere && !overlapsStart) continue;
            if (pendingNoteOffCount >= maximumPendingNoteOffs) continue;
            const int on = startsHere
                ? juce::jlimit(0, samples - 1,
                    static_cast<int>(std::llround((noteStartBeat - start) / beatPerSample)))
                : 0;
            queueVoiceEvent(FIMidiVoiceOwnership::snapshotTrackOwner(static_cast<std::size_t>(trackIndex)), true, track.midiChannel, note.note, note.velocity, on);
            if(offBeat<end)
            {
                const int off=juce::jlimit(0,samples-1,static_cast<int>(std::llround((offBeat-start)/beatPerSample)));
                queueVoiceEvent(FIMidiVoiceOwnership::snapshotTrackOwner(static_cast<std::size_t>(trackIndex)), false, track.midiChannel, note.note, 0, off);
            }
            else pendingNoteOffs[pendingNoteOffCount++] = { offBeat, note.note, track.midiChannel, trackIndex };
        }
    }
    internalBeatPosition=end; expectedNextBeat=end; havePreviousBlock=true; wasPlaying=true;
    noteSnapshot->releaseRead(token);
}

void FIRealtimeEngine::generateMidiByDestination(
    std::array<juce::MidiBuffer, maximumTracks>& trackOutputs,
    juce::MidiBuffer& percussionOutput, int samples)
{
    for (auto& output : trackOutputs)
        output.clear();
    percussionOutput.clear();

    if (outputMode == OutputMode::Merged)
    {
        // A wrapper must not leave notes sounding on the previous output topology.
        for (auto& output : trackOutputs)
            for (int channel = 1; channel <= 16; ++channel)
                output.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
        for (int channel = 1; channel <= 16; ++channel)
            percussionOutput.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
        if (voiceOwnership != nullptr)
            voiceOwnership->reset();
        resetDestinationVoiceOwnership();
        for (auto& track : tracks)
        {
            track.lastVolumeCC.store(-1, std::memory_order_relaxed);
            track.lastPanCC.store(-1, std::memory_order_relaxed);
        }
    }
    outputMode = OutputMode::PerDestination;

    voiceEventCount = 0;
    nextVoiceEventOrder = 0;
    voiceEventOverflow = false;
    generateSnapshotMidi(samples);

    bool anySolo = false;
    for (const auto& track : tracks)
        anySolo = anySolo || (track.active.load(std::memory_order_relaxed)
            && track.solo.load(std::memory_order_relaxed));

    for (int i = 0; i < maximumTracks; ++i)
    {
        auto& track = tracks[static_cast<std::size_t>(i)];
        const bool active = track.active.load(std::memory_order_relaxed);
        const auto parameters = track.generator.getParameters();
        const int channel = parameters.midiChannel;
        const int volume = juce::jlimit(0, 127, static_cast<int>(std::lround(
            track.volume.load(std::memory_order_relaxed) * 127.0f)));
        const int pan = juce::jlimit(0, 127, static_cast<int>(std::lround(
            (track.pan.load(std::memory_order_relaxed) + 1.0f) * 63.5f)));

        auto& output = trackOutputs[static_cast<std::size_t>(i)];
        if (active && track.lastVolumeCC.exchange(volume) != volume)
            output.addEvent(juce::MidiMessage::controllerEvent(channel, 7, volume), 0);
        if (active && track.lastPanCC.exchange(pan) != pan)
            output.addEvent(juce::MidiMessage::controllerEvent(channel, 10, pan), 0);

        const bool snapshotHasNotes = noteSnapshot != nullptr
            && (!snapshotReadSucceeded || snapshotTrackHasNotes[static_cast<std::size_t>(i)]);
        const bool suppressed = !active || snapshotHasNotes
            || track.muted.load(std::memory_order_relaxed)
            || (anySolo && !track.solo.load(std::memory_order_relaxed));
        track.generator.setRuntimeSuppressed(suppressed);
        generatorScratch.clear();
        track.generator.generateMidi(generatorScratch, samples);
        collectGeneratorEvents(FIMidiVoiceOwnership::stepTrackOwner(static_cast<std::size_t>(i)));
    }

    for (int i = 0; i < 40; ++i)
    {
        auto& pad = percussionPads[static_cast<std::size_t>(i)];
        const bool suppressed = !pad.enabled.load(std::memory_order_relaxed)
            || pad.muted.load(std::memory_order_relaxed);
        pad.generator.setRuntimeSuppressed(suppressed);
        generatorScratch.clear();
        pad.generator.generateMidi(generatorScratch, samples);
        collectGeneratorEvents(FIMidiVoiceOwnership::percussionPadOwner(static_cast<std::size_t>(i)));
    }

    flushOwnedVoiceEventsByDestination(trackOutputs, percussionOutput);
}

void FIRealtimeEngine::generateMidi(juce::MidiBuffer& out,int samples)
{
 if (outputMode == OutputMode::PerDestination)
 {
  for (int channel = 1; channel <= 16; ++channel)
   out.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
  if (voiceOwnership) voiceOwnership->reset();
  resetDestinationVoiceOwnership();
  for (auto& track : tracks)
  {
   track.lastVolumeCC.store(-1, std::memory_order_relaxed);
   track.lastPanCC.store(-1, std::memory_order_relaxed);
  }
 }
 outputMode = OutputMode::Merged;
 voiceEventCount = 0; nextVoiceEventOrder = 0; voiceEventOverflow = false;
 generateSnapshotMidi(samples);
 bool anySolo=false;for(const auto& t:tracks)anySolo=anySolo||(t.active.load(std::memory_order_relaxed)&&t.solo.load(std::memory_order_relaxed));
 for(int i=0;i<maximumTracks;++i){auto& t=tracks[(size_t)i];const bool active=t.active.load(std::memory_order_relaxed);
  const auto p0=t.generator.getParameters();const int ch=p0.midiChannel;
  const int vol=juce::jlimit(0,127,(int)std::lround(t.volume.load(std::memory_order_relaxed)*127.0f));
  const int pan=juce::jlimit(0,127,(int)std::lround((t.pan.load(std::memory_order_relaxed)+1.0f)*63.5f));
  if(active&&t.lastVolumeCC.exchange(vol)!=vol)out.addEvent(juce::MidiMessage::controllerEvent(ch,7,vol),0);
  if(active&&t.lastPanCC.exchange(pan)!=pan)out.addEvent(juce::MidiMessage::controllerEvent(ch,10,pan),0);
  const bool snapshotHasNotes = noteSnapshot != nullptr
      && (!snapshotReadSucceeded || snapshotTrackHasNotes[static_cast<std::size_t>(i)]);
  const bool suppressed = !active || snapshotHasNotes
      || t.muted.load(std::memory_order_relaxed)
      || (anySolo && !t.solo.load(std::memory_order_relaxed));
  t.generator.setRuntimeSuppressed(suppressed);
  generatorScratch.clear();
  t.generator.generateMidi(generatorScratch, samples);
  collectGeneratorEvents(FIMidiVoiceOwnership::stepTrackOwner(static_cast<std::size_t>(i)));
 }
 for(int i=0;i<40;++i){
  auto& pad=percussionPads[(size_t)i];
  const bool suppressed = !pad.enabled.load(std::memory_order_relaxed)
      || pad.muted.load(std::memory_order_relaxed);
  pad.generator.setRuntimeSuppressed(suppressed);
  generatorScratch.clear();
  pad.generator.generateMidi(generatorScratch,samples);
  collectGeneratorEvents(FIMidiVoiceOwnership::percussionPadOwner(static_cast<std::size_t>(i)));
 }
 flushOwnedVoiceEvents(out);
}
juce::String FIRealtimeEngine::getSectionName(int section)
{
 return section>=0&&section<sectionCount?juce::String(sectionNames[(size_t)section]):juce::String{};
}
void FIRealtimeEngine::setActiveSection(int section) noexcept
{
 if(section<0||section>=sectionCount||section==activeSection)return;
 for(int i=0;i<maximumTracks;++i){auto p=getParameters(i);p.stepMask=sectionMasks[(size_t)section][(size_t)i];tracks[(size_t)i].generator.setParameters(p);}
 activeSection=section;
 pendingSectionOriginReset.store(true, std::memory_order_release);
}
int FIRealtimeEngine::getSectionBars(int section) const noexcept
{
 return section>=0&&section<sectionCount?sectionBars[(size_t)section]:4;
}
void FIRealtimeEngine::setSectionBars(int section,int bars) noexcept
{
 if(section>=0&&section<sectionCount)sectionBars[(size_t)section]=juce::jlimit(1,64,bars);
}
void FIRealtimeEngine::saveToConfig(ConfigService& c) const
{
 c.setInt("fi.realtime.activeSection",activeSection);
 for(int section=0;section<sectionCount;++section){const auto prefix="fi.realtime.section."+juce::String(section)+".";c.setInt(prefix+"bars",sectionBars[(size_t)section]);for(int track=0;track<maximumTracks;++track)c.setInt(prefix+"track."+juce::String(track)+".mask",sectionMasks[(size_t)section][(size_t)track]);}

 for(int i=0;i<40;++i){const auto p=percussionPads[(size_t)i].generator.getParameters();const auto k="fi.realtime.pad."+juce::String(i)+".";c.setInt(k+"enabled",percussionPads[(size_t)i].enabled.load()?1:0);c.setInt(k+"locked",percussionPads[(size_t)i].locked.load(std::memory_order_acquire)?1:0);c.setInt(k+"velocity",p.velocity);c.setInt(k+"mask",p.stepMask);}
 for(int i=0;i<maximumTracks;++i){const auto k="fi.realtime.track."+juce::String(i)+".";const auto p=getParameters(i);
  c.setInt(k+"mask",p.stepMask);c.setInt(k+"root",p.rootNote);c.setInt(k+"scale",p.scale);c.setInt(k+"velocity",p.velocity);
  c.setInt(k+"enabled",p.enabled);c.setInt(k+"tempo",(int)std::lround(p.tempoBpm*100.0f));c.setInt(k+"division",p.stepDivision);c.setInt(k+"gate",(int)std::lround(p.gate*1000.0f));}
}
void FIRealtimeEngine::loadFromConfig(const ConfigService& c) noexcept
{
 for(int i=0;i<40;++i){const auto k="fi.realtime.pad."+juce::String(i)+".";const int velocity=juce::jlimit(1,127,c.getInt(k+"velocity",96));const auto mask=static_cast<std::uint16_t>(c.getInt(k+"mask",1u<<(i%16)));setPad(i,c.getInt(k+"enabled",0)!=0,false,c.getInt(k+"locked",0)!=0,velocity,mask);}
 for(int i=0;i<maximumTracks;++i){const auto k="fi.realtime.track."+juce::String(i)+".";auto p=getParameters(i);
  p.stepMask=(std::uint16_t)c.getInt(k+"mask",p.stepMask);p.rootNote=juce::jlimit(0,127,c.getInt(k+"root",p.rootNote));
  p.scale=juce::jlimit(0,2,c.getInt(k+"scale",p.scale));p.velocity=juce::jlimit(1,127,c.getInt(k+"velocity",p.velocity));
  p.enabled=c.getInt(k+"enabled",p.enabled?1:0)!=0;p.tempoBpm=juce::jlimit(30.0f,300.0f,c.getInt(k+"tempo",11000)/100.0f);
  p.stepDivision=c.getInt(k+"division",p.stepDivision);p.gate=juce::jlimit(0.1f,1.0f,c.getInt(k+"gate",780)/1000.0f);tracks[(size_t)i].generator.setParameters(p);}
 for(int section=0;section<sectionCount;++section){const auto prefix="fi.realtime.section."+juce::String(section)+".";sectionBars[(size_t)section]=juce::jlimit(1,64,c.getInt(prefix+"bars",sectionBars[(size_t)section]));for(int track=0;track<maximumTracks;++track){const auto key=prefix+"track."+juce::String(track)+".mask";sectionMasks[(size_t)section][(size_t)track]=static_cast<std::uint16_t>(c.getInt(key,sectionMasks[(size_t)section][(size_t)track]));}}
 activeSection=juce::jlimit(0,sectionCount-1,c.getInt("fi.realtime.activeSection",0));
 // Always apply the selected section's saved masks, including section zero.
 // setActiveSection() intentionally no-ops when the requested section is already active,
 // which is not sufficient during restoration after generator parameters were loaded.
 for(int track=0;track<maximumTracks;++track){auto p=getParameters(track);p.stepMask=sectionMasks[(size_t)activeSection][(size_t)track];tracks[(size_t)track].generator.setParameters(p);}
}
}
