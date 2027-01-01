#include "MusicVidyaCreativeWorkspaceComponent.h"
#include "../../UI/Theme.h"
#include <thread>

namespace mbp::office
{

bool AudioWaveformSelectionComponent::loadFile(const juce::File& audioFile, juce::String& report)
{
    juce::AudioFormatManager manager; manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(manager.createReaderFor(audioFile));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0
        || reader->lengthInSamples > 1800.0 * reader->sampleRate)
    { report = "Waveform preview needs a supported audio file up to 30 minutes."; return false; }
    constexpr int bins = 1024;
    peakEnvelope.assign(bins, 0.0f);
    const int channels = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
    for (int bin = 0; bin < bins; ++bin)
    {
        const int first = static_cast<int>((static_cast<juce::int64>(bin) * reader->lengthInSamples) / bins);
        const int last = static_cast<int>((static_cast<juce::int64>(bin + 1) * reader->lengthInSamples) / bins);
        const int count = juce::jmax(1, last - first);
        juce::AudioBuffer<float> block(channels, count); block.clear();
        if (!reader->read(&block, 0, count, first, true, channels > 1))
        { report = "Could not decode audio while building waveform."; peakEnvelope.clear(); return false; }
        float peak = 0.0f;
        for (int ch = 0; ch < channels; ++ch)
            for (int sample = 0; sample < count; ++sample)
                peak = juce::jmax(peak, std::abs(block.getSample(ch, sample)));
        peakEnvelope[static_cast<std::size_t>(bin)] = peak;
    }
    durationSeconds = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
    selectionStart = 0.0;
    selectionEnd = 0.0; // Require an explicit drag selection; never default to replacing the entire recording.
    dragAnchor = 0.0;
    repaint();
    report = "Loaded " + audioFile.getFileName() + " (" + juce::String(durationSeconds, 2) + " seconds).";
    return true;
}

double AudioWaveformSelectionComponent::timeAtX(float x) const noexcept
{
    const auto bounds = getLocalBounds().toFloat().reduced(8.0f, 12.0f);
    if (durationSeconds <= 0.0 || bounds.getWidth() <= 0.0f) return 0.0;
    return juce::jlimit(0.0, durationSeconds,
        (static_cast<double>(x - bounds.getX()) / bounds.getWidth()) * durationSeconds);
}

void AudioWaveformSelectionComponent::updateSelection(double currentTime)
{
    const double minimum = juce::jmin(0.02, durationSeconds);
    selectionStart = juce::jlimit(0.0, durationSeconds, juce::jmin(dragAnchor, currentTime));
    selectionEnd = juce::jlimit(selectionStart + minimum, durationSeconds, juce::jmax(dragAnchor, currentTime));
    if (selectionEnd <= selectionStart) selectionStart = juce::jmax(0.0, selectionEnd - minimum);
    repaint();
    if (onSelectionChanged) onSelectionChanged(selectionStart, selectionEnd);
}

void AudioWaveformSelectionComponent::mouseDown(const juce::MouseEvent& event)
{
    dragAnchor = timeAtX(event.position.x);
    updateSelection(dragAnchor + 0.02);
}

void AudioWaveformSelectionComponent::mouseDrag(const juce::MouseEvent& event)
{
    updateSelection(timeAtX(event.position.x));
}

void AudioWaveformSelectionComponent::paint(juce::Graphics& g)
{
    g.fillAll(Theme::panel);
    auto bounds = getLocalBounds().toFloat().reduced(8.0f, 12.0f);
    g.setColour(Theme::panelEdge); g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
    if (peakEnvelope.empty() || durationSeconds <= 0.0)
    {
        g.setColour(Theme::muted);
        g.drawText("LOAD AUDIO WAVEFORM — drag to select a section", getLocalBounds(), juce::Justification::centred);
        return;
    }
    const float xStart = bounds.getX() + static_cast<float>(selectionStart / durationSeconds) * bounds.getWidth();
    const float xEnd = bounds.getX() + static_cast<float>(selectionEnd / durationSeconds) * bounds.getWidth();
    g.setColour(Theme::glow.withAlpha(0.16f));
    g.fillRect(juce::Rectangle<float>(xStart, bounds.getY(), juce::jmax(1.0f, xEnd - xStart), bounds.getHeight()));
    const float centre = bounds.getCentreY();
    const float half = bounds.getHeight() * 0.44f;
    g.setColour(Theme::sky);
    for (size_t i = 0; i < peakEnvelope.size(); ++i)
    {
        const float x = bounds.getX() + static_cast<float>(i) * bounds.getWidth() / static_cast<float>(peakEnvelope.size());
        const float height = juce::jmax(1.0f, peakEnvelope[i] * half);
        g.drawLine(x, centre - height, x, centre + height, 1.0f);
    }
    g.setColour(Theme::warning);
    g.drawVerticalLine(juce::roundToInt(xStart), bounds.getY(), bounds.getBottom());
    g.drawVerticalLine(juce::roundToInt(xEnd), bounds.getY(), bounds.getBottom());
    g.setColour(Theme::muted);
    g.drawText(juce::String(selectionStart, 2) + " s  —  " + juce::String(selectionEnd, 2) + " s",
        bounds.toNearestInt().removeFromBottom(15), juce::Justification::centred);
}

MusicVidyaCreativeWorkspaceComponent::MusicVidyaCreativeWorkspaceComponent(OfficeRuntime& runtime)
    : officeRuntime(runtime)
{
    addAndMakeVisible(waveformSelection);
    waveformSelection.onSelectionChanged = [this](double start, double end)
    {
        sectionStartEditor.setText(juce::String(start, 2), juce::dontSendNotification);
        sectionEndEditor.setText(juce::String(end, 2), juce::dontSendNotification);
    };
    for (auto* combo : { &presetChoice, &listChoice, &entryChoice, &sourceChoice, &scaleChoice, &meterChoice,
        &phraseCountChoice, &styleChoice, &arcModeChoice, &pitchModeChoice, &melodyModeChoice, &motifModeChoice })
        addAndMakeVisible(*combo);
    for (auto* editor : { &presetName, &listName, &entryTitle, &entryContent, &sourceReference, &keyEditor, &bpmEditor, &songPromptEditor, &songLyricsEditor, &sectionStartEditor, &sectionEndEditor })
    {
        editor->setColour(juce::TextEditor::backgroundColourId, Theme::panel);
        editor->setColour(juce::TextEditor::textColourId, Theme::ice);
        addAndMakeVisible(*editor);
    }
    presetName.setTextToShowWhenEmpty("Preset name", Theme::muted);
    listName.setTextToShowWhenEmpty("List name", Theme::muted);
    entryTitle.setTextToShowWhenEmpty("Knowledge title", Theme::muted);
    entryContent.setMultiLine(true); entryContent.setReturnKeyStartsNewLine(true);
    entryContent.setScrollbarsShown(true);
    entryContent.setTextToShowWhenEmpty("Extracted passage / interpreted knowledge", Theme::muted);
    sourceReference.setTextToShowWhenEmpty("PDF page 4 / audio 00:12–00:30", Theme::muted);
    keyEditor.setText("C", juce::dontSendNotification);
    bpmEditor.setText("100", juce::dontSendNotification);
    songPromptEditor.setMultiLine(true); songPromptEditor.setReturnKeyStartsNewLine(true);
    songPromptEditor.setScrollbarsShown(true);
    songPromptEditor.setTextToShowWhenEmpty("Song brief: genre, mood, instruments, vocal character, production, language, story...", Theme::muted);
    songLyricsEditor.setMultiLine(true); songLyricsEditor.setReturnKeyStartsNewLine(true);
    songLyricsEditor.setScrollbarsShown(true);
    songLyricsEditor.setTextToShowWhenEmpty("Optional lyrics. Use [Verse 1], [Pre-Chorus], [Chorus], [Verse 2], [Bridge], [Final Chorus], [Outro] section tags.", Theme::muted);
    sectionStartEditor.setText("0.0", juce::dontSendNotification);
    sectionEndEditor.setText("30.0", juce::dontSendNotification);
    sectionStartEditor.setTextToShowWhenEmpty("Start seconds", Theme::muted);
    sectionEndEditor.setTextToShowWhenEmpty("End seconds", Theme::muted);
    scaleChoice.addItem("Major", 1); scaleChoice.addItem("Natural minor", 2);
    scaleChoice.addItem("Harmonic minor", 3); scaleChoice.addItem("Major pentatonic", 4);
    scaleChoice.addItem("Minor pentatonic", 5); scaleChoice.addItem("Melodic minor", 6);
    scaleChoice.addItem("Hungarian minor", 7); scaleChoice.addItem("Spanish", 8);
    scaleChoice.addItem("Hindu", 9); scaleChoice.addItem("Double harmonic", 10);
    scaleChoice.addItem("Arabic", 11); scaleChoice.addItem("Gregorian Dorian", 12);
    scaleChoice.addItem("Jazz", 13); scaleChoice.addItem("Blues", 14);
    scaleChoice.setSelectedId(1);
    for (int count : { 5, 10, 12, 20, 30, 50, 95 }) phraseCountChoice.addItem(juce::String(count), count);
    phraseCountChoice.setSelectedId(12);
    styleChoice.addItem("General", 1); styleChoice.addItem("Jazz", 2);
    styleChoice.addItem("Spanish", 3); styleChoice.addItem("Gypsy", 4);
    styleChoice.addItem("Folk", 5); styleChoice.addItem("Classical", 6);
    styleChoice.addItem("Electronic", 7); styleChoice.setSelectedId(1);
    arcModeChoice.addItem("Balanced ARC", 1); arcModeChoice.addItem("Random ARC", 2);
    arcModeChoice.addItem("Algorithm ARC", 3); arcModeChoice.addItem("Variable ARC", 4);
    arcModeChoice.setSelectedId(1);
    pitchModeChoice.addItem("Regular pitch", 1); pitchModeChoice.addItem("Free pitch", 2);
    pitchModeChoice.setSelectedId(1);
    melodyModeChoice.addItem("Simple melody", 1); melodyModeChoice.addItem("Complex melody", 2);
    melodyModeChoice.setSelectedId(1);
    motifModeChoice.addItem("Basic motif", 1); motifModeChoice.addItem("Full motif", 2);
    motifModeChoice.setSelectedId(2);
    advancedPhraseButton.setToggleState(true, juce::dontSendNotification);
    meterChoice.addItem("4/4", 1); meterChoice.addItem("3/4", 2);
    meterChoice.addItem("6/8", 3); meterChoice.addItem("7/8", 4);
    meterChoice.setSelectedId(1);
    for (auto* button : { &createPresetButton, &renamePresetButton, &duplicatePresetButton, &deletePresetButton,
        &createListButton, &renameListButton, &duplicateListButton, &deleteListButton, &moveListButton,
        &addEntryButton, &approveEntryButton, &rejectEntryButton, &deleteEntryButton,
        &exportPresetButton, &generateMidiButton, &virtualMotifButton, &fullSongButton, &renderAudioButton, &loadWaveformButton, &replaceSectionButton, &separateStemsButton, &generateAiInstrumentalButton })
        addAndMakeVisible(*button);

    presetChoice.onChange = [this] { refreshLists(); };
    listChoice.onChange = [this] { refreshEntries(); };
    entryChoice.onChange = [this]
    {
        const auto id = selectedEntryId();
        for (const auto& entry : officeRuntime.creativeLibrary().entries())
            if (entry.id == id)
            {
                entryTitle.setText(entry.title, juce::dontSendNotification);
                entryContent.setText(entry.content, juce::dontSendNotification);
                sourceReference.setText(entry.sourceReference, juce::dontSendNotification);
                break;
            }
    };
    createPresetButton.onClick = [this]
    {
        CreativePreset created; juce::String error;
        if (!officeRuntime.creativeLibrary().createPreset(presetName.getText(), created, error))
            setStatus(error, false);
        else { presetName.clear(); refreshPresets(); presetChoice.setSelectedId(presetIds.indexOf(created.id) + 1, juce::dontSendNotification); setStatus("Preset created."); }
    };
    renamePresetButton.onClick = [this]
    {
        juce::String error;
        if (!officeRuntime.creativeLibrary().renamePreset(selectedPresetId(), presetName.getText(), error)) setStatus(error, false);
        else { refreshPresets(); setStatus("Preset renamed."); }
    };
    duplicatePresetButton.onClick = [this]
    {
        CreativePreset created; juce::String error;
        const auto name = presetName.getText().trim().isEmpty() ? "Copy of preset" : presetName.getText();
        if (!officeRuntime.creativeLibrary().duplicatePreset(selectedPresetId(), name, created, error)) setStatus(error, false);
        else { refreshPresets(); presetChoice.setSelectedId(presetIds.indexOf(created.id) + 1); setStatus("Preset and nested knowledge duplicated."); }
    };
    deletePresetButton.onClick = [this]
    {
        const auto id = selectedPresetId();
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon, "Delete preset",
            "Delete this preset, its lists and their entries? Original source files remain in the research library.",
            "DELETE", "CANCEL", this, juce::ModalCallbackFunction::create([safe, id](int result)
            {
                if (safe == nullptr || result == 0) return;
                juce::String error;
                if (!safe->officeRuntime.creativeLibrary().deletePreset(id, error)) safe->setStatus(error, false);
                else { safe->refreshPresets(); safe->setStatus("Preset deleted; source materials were preserved."); }
            }));
    };
    createListButton.onClick = [this]
    {
        CreativeKnowledgeList created; juce::String error;
        if (!officeRuntime.creativeLibrary().createList(selectedPresetId(), listName.getText(), created, error)) setStatus(error, false);
        else { listName.clear(); refreshLists(); setStatus("Knowledge list created."); }
    };
    renameListButton.onClick = [this]
    {
        juce::String error;
        if (!officeRuntime.creativeLibrary().renameList(selectedListId(), listName.getText(), error)) setStatus(error, false);
        else { refreshLists(); setStatus("List renamed."); }
    };
    duplicateListButton.onClick = [this]
    {
        CreativeKnowledgeList created; juce::String error;
        const auto name = listName.getText().trim().isEmpty() ? "Copy of list" : listName.getText();
        if (!officeRuntime.creativeLibrary().duplicateList(selectedListId(), name, created, error)) setStatus(error, false);
        else { refreshLists(); setStatus("List and its knowledge duplicated."); }
    };
    deleteListButton.onClick = [this]
    {
        const auto id = selectedListId();
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon, "Delete list",
            "Delete this list and its entries? Original source files remain untouched.",
            "DELETE", "CANCEL", this, juce::ModalCallbackFunction::create([safe, id](int result)
            {
                if (safe == nullptr || result == 0) return;
                juce::String error;
                if (!safe->officeRuntime.creativeLibrary().deleteList(id, error)) safe->setStatus(error, false);
                else { safe->refreshLists(); safe->setStatus("List deleted; source materials were preserved."); }
            }));
    };
    moveListButton.onClick = [this]
    {
        const auto current = selectedPresetId();
        juce::StringArray names; juce::StringArray ids;
        for (const auto& p : officeRuntime.creativeLibrary().presets())
            if (p.id != current) { names.add(p.name); ids.add(p.id); }
        if (ids.isEmpty()) { setStatus("Create another preset before moving a list.", false); return; }
        juce::PopupMenu menu;
        for (int i = 0; i < names.size(); ++i) menu.addItem(i + 1, names[i]);
        const auto safe = juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent>(this);
        menu.showMenuAsync(juce::PopupMenu::Options(), [safe, ids](int result)
        {
            if (safe == nullptr || result <= 0 || result > ids.size()) return;
            juce::String error;
            if (!safe->officeRuntime.creativeLibrary().moveList(safe->selectedListId(), ids[result - 1], error))
                safe->setStatus(error, false);
            else { safe->refreshPresets(); safe->setStatus("List moved; its source-linked entries were retained."); }
        });
    };
    addEntryButton.onClick = [this]
    {
        CreativeKnowledgeEntry entry;
        entry.listId = selectedListId();
        entry.title = entryTitle.getText().trim();
        entry.content = entryContent.getText().trim();
        entry.sourceMaterialId = selectedSourceId();
        entry.sourceReference = sourceReference.getText().trim();
        entry.confidence = 0.35;
        CreativeKnowledgeEntry created; juce::String error;
        if (!officeRuntime.creativeLibrary().addEntry(entry, created, error)) setStatus(error, false);
        else { refreshEntries(); setStatus("Candidate saved with source reference. It is not yet approved."); }
    };
    approveEntryButton.onClick = [this]
    {
        const auto entryId = selectedEntryId();
        const CreativeKnowledgeEntry* selected = nullptr;
        for (const auto& entry : officeRuntime.creativeLibrary().entries())
            if (entry.id == entryId) { selected = &entry; break; }
        if (selected == nullptr) { setStatus("Select a knowledge entry first.", false); return; }
        bool sourceVerifiedByResearch = false;
        for (const auto& material : officeRuntime.learningSystem().materials())
        {
            if (material.id != selected->sourceMaterialId || !material.deepResearchComplete) continue;
            const juce::File source(material.path);
            sourceVerifiedByResearch = source.existsAsFile()
                && source.getSize() == material.fileSize
                && juce::SHA256(source).toHexString().equalsIgnoreCase(material.checksum);
            break;
        }
        if (!sourceVerifiedByResearch)
        {
            setStatus("Approval blocked: the linked source must finish BOSS-2 evidence review and pass its stored SHA-256 check.", false);
            return;
        }
        juce::String error;
        if (!officeRuntime.creativeLibrary().setEntryState(entryId, CreativeKnowledgeState::Approved, error))
            setStatus(error, false);
        else { refreshEntries(); setStatus("Knowledge approved after source integrity and completed research checks; now available to BOSS-1."); }
    };
    rejectEntryButton.onClick = [this]
    {
        juce::String error;
        if (!officeRuntime.creativeLibrary().setEntryState(selectedEntryId(), CreativeKnowledgeState::Rejected, error))
            setStatus(error, false);
        else { refreshEntries(); setStatus("Knowledge rejected; excluded from composition."); }
    };
    deleteEntryButton.onClick = [this]
    {
        juce::String error;
        if (!officeRuntime.creativeLibrary().deleteEntry(selectedEntryId(), error)) setStatus(error, false);
        else { refreshEntries(); setStatus("Knowledge entry deleted; original source file preserved."); }
    };
    exportPresetButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser>("Export Music Vidya preset",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("MusicVidya-Preset.json"), "*.json");
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& chooser)
            {
                if (safe == nullptr) return;
                juce::String error;
                if (!safe->officeRuntime.creativeLibrary().exportPreset(safe->selectedPresetId(), chooser.getResult(), error))
                    safe->setStatus(error, false);
                else safe->setStatus("Preset exported with all lists, source references, confidence and review states.");
            });
    };
    generateMidiButton.onClick = [this]
    {
        const auto context = officeRuntime.creativeLibrary().approvedContext(selectedPresetId(), selectedListId());
        if (context.isEmpty()) { setStatus("No approved knowledge in this selection. Candidate/rejected material cannot be used.", false); return; }
        CompositionBrief brief;
        brief.requestedKey = keyEditor.getText().trim();
        static const char* availableScales[] = { "major", "natural minor", "harmonic minor",
            "major pentatonic", "minor pentatonic", "melodic minor", "Hungarian minor",
            "Spanish", "Hindu", "Double harmonic", "Arabic", "Gregorian Dorian", "Jazz", "Blues" };
        brief.requestedScale = availableScales[juce::jlimit(0, 13, scaleChoice.getSelectedId() - 1)];
        brief.tempoBpm = bpmEditor.getText().getDoubleValue();
        brief.tempoWasSpecified = brief.tempoBpm >= 20.0 && brief.tempoBpm <= 300.0;
        const int meter = meterChoice.getSelectedId();
        brief.meterNumerator = meter == 2 ? 3 : (meter == 3 ? 6 : (meter == 4 ? 7 : 4));
        brief.meterDenominator = meter == 3 || meter == 4 ? 8 : 4;
        brief.meterWasSpecified = true;
        brief.sectionPlan.add("Intro"); brief.sectionPlan.add("Theme"); brief.sectionPlan.add("Variation");
        brief.sectionPlan.add("Interlude"); brief.sectionPlan.add("Return"); brief.sectionPlan.add("Outro");
        const auto directory = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("MAD BOY PRAKASH").getChildFile("Compositions");
        const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
        const auto destination = directory.getChildFile("PRO-VIDYA-" + stamp + ".mid");
        juce::String error;
        if (!Boss1MidiComposer::renderKnowledgeGuided(brief, context, destination, error))
            setStatus("MIDI creation failed: " + error, false);
        else
        {
            auto* manifest = new juce::DynamicObject();
            manifest->setProperty("presetId", selectedPresetId());
            manifest->setProperty("listId", selectedListId());
            manifest->setProperty("approvedKnowledge", context);
            manifest->setProperty("midiFile", destination.getFullPathName());
            manifest->setProperty("createdAt", juce::Time::getCurrentTime().toISO8601(true));
            const auto briefFile = destination.withFileExtension(".knowledge.json");
            briefFile.replaceWithText(juce::JSON::toString(juce::var(manifest), true));
            setStatus("Original multitrack MIDI created: " + destination.getFullPathName() + ". Knowledge provenance saved beside it.");
        }
    };


    virtualMotifButton.onClick = [this]
    {
        CompositionBrief brief;
        brief.requestedKey = keyEditor.getText().trim();
        static const char* scales[] = { "major", "natural minor", "harmonic minor",
            "major pentatonic", "minor pentatonic", "melodic minor", "Hungarian minor",
            "Spanish", "Hindu", "Double harmonic", "Arabic", "Gregorian Dorian", "Jazz", "Blues" };
        const int scaleIndex = juce::jlimit(0, 13, scaleChoice.getSelectedId() - 1);
        brief.requestedScale = scales[scaleIndex];
        brief.tempoBpm = bpmEditor.getText().getDoubleValue();
        brief.tempoWasSpecified = brief.tempoBpm >= 20.0 && brief.tempoBpm <= 300.0;
        const int meter = meterChoice.getSelectedId();
        brief.meterNumerator = meter == 2 ? 3 : (meter == 3 ? 6 : (meter == 4 ? 7 : 4));
        brief.meterDenominator = meter == 3 || meter == 4 ? 8 : 4;
        brief.meterWasSpecified = true;
        brief.sectionPlan.add("Motif"); brief.sectionPlan.add("Development");
        brief.sectionPlan.add("Cadence");
        VirtualComposerSettings settings;
        settings.phraseCount = phraseCountChoice.getSelectedId();
        settings.style = static_cast<VirtualComposerStyle>(juce::jlimit(0, 6, styleChoice.getSelectedId() - 1));
        settings.arcMode = static_cast<VirtualComposerArcMode>(juce::jlimit(0, 3, arcModeChoice.getSelectedId() - 1));
        settings.pitchMode = pitchModeChoice.getSelectedId() == 2
            ? VirtualComposerPitchMode::Free : VirtualComposerPitchMode::Regular;
        settings.melodyMode = melodyModeChoice.getSelectedId() == 2
            ? VirtualComposerMelodyMode::Complex : VirtualComposerMelodyMode::Simple;
        settings.motifMode = motifModeChoice.getSelectedId() == 1
            ? VirtualComposerMotifMode::Basic : VirtualComposerMotifMode::Full;
        settings.advancedPhraseDevelopment = advancedPhraseButton.getToggleState();
        settings.includeAccompaniment = true;
        const auto directory = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("MAD BOY PRAKASH").getChildFile("Virtual Motifs");
        const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
        const auto destination = directory.getChildFile("BOSS1-MOTIFS-" + stamp + ".mid");
        juce::String report;
        int actualSeed = 0;
        if (!Boss1MidiComposer::renderVirtualMotifSession(brief, settings, destination, report, &actualSeed))
        {
            setStatus("Virtual composer failed: " + report, false);
            return;
        }
        auto* manifest = new juce::DynamicObject();
        manifest->setProperty("generator", "MAD BOY BOSS-1 Virtual Motif Composer");
        manifest->setProperty("seed", actualSeed);
        manifest->setProperty("phraseCount", settings.phraseCount);
        manifest->setProperty("key", brief.requestedKey);
        manifest->setProperty("scale", brief.requestedScale);
        manifest->setProperty("tempoBpm", brief.tempoBpm);
        manifest->setProperty("meterNumerator", brief.meterNumerator);
        manifest->setProperty("meterDenominator", brief.meterDenominator);
        manifest->setProperty("style", styleChoice.getText());
        manifest->setProperty("arcMode", arcModeChoice.getText());
        manifest->setProperty("pitchMode", pitchModeChoice.getText());
        manifest->setProperty("melodyMode", melodyModeChoice.getText());
        manifest->setProperty("motifMode", motifModeChoice.getText());
        manifest->setProperty("advancedPhraseDevelopment", settings.advancedPhraseDevelopment);
        manifest->setProperty("midiFile", destination.getFullPathName());
        manifest->setProperty("createdAt", juce::Time::getCurrentTime().toISO8601(true));
        destination.withFileExtension(".session.json").replaceWithText(
            juce::JSON::toString(juce::var(manifest), true));
        setStatus(report + " Seed " + juce::String(actualSeed) + ". Session details saved beside MIDI.");
    };


    renderAudioButton.onClick = [this]
    {
        if (!lastGeneratedSongMidi.existsAsFile())
        { setStatus("Generate a full song first; its MIDI take is required.", false); return; }
        const auto destination = lastGeneratedSongMidi.withFileExtension(".instrumental-preview.wav");
        juce::String report;
        if (!Boss1MidiComposer::renderInstrumentalWave(lastGeneratedSongMidi, destination, report))
            setStatus(report, false);
        else setStatus(report + " Saved: " + destination.getFullPathName());
    };
    loadWaveformButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser>("Load audio waveform", juce::File(),
            "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& chooser)
            {
                if (safe == nullptr || !chooser.getResult().existsAsFile()) return;
                juce::String report;
                if (!safe->waveformSelection.loadFile(chooser.getResult(), report))
                { safe->setStatus(report, false); return; }
                safe->selectedSectionSource = chooser.getResult();
                const auto selection = safe->waveformSelection.getSelection();
                safe->sectionStartEditor.setText(juce::String(selection.getStart(), 2), juce::dontSendNotification);
                safe->sectionEndEditor.setText(juce::String(selection.getEnd(), 2), juce::dontSendNotification);
                safe->setStatus(report + " Drag across the waveform to select the section to replace.");
            });
    };
    replaceSectionButton.onClick = [this]
    {
        if (!selectedSectionSource.existsAsFile())
        { setStatus("Load an original audio waveform first.", false); return; }
        fileChooser = std::make_unique<juce::FileChooser>("Choose replacement audio for selected waveform range",
            juce::File(), "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& chooser)
            {
                if (safe == nullptr || !chooser.getResult().existsAsFile()) return;
                const auto replacement = chooser.getResult();
                const double start = safe->sectionStartEditor.getText().getDoubleValue();
                const double end = safe->sectionEndEditor.getText().getDoubleValue();
                const auto output = safe->selectedSectionSource.getSiblingFile(
                    safe->selectedSectionSource.getFileNameWithoutExtension() + "-section-edited.wav");
                juce::String report;
                if (!Boss1MidiComposer::replaceAudioSection(safe->selectedSectionSource, replacement,
                    start, end, output, 60.0, report))
                    safe->setStatus(report, false);
                else safe->setStatus(report + " Saved: " + output.getFullPathName());
            });
    };
    generateAiInstrumentalButton.onClick = [this]
    {
        const auto prompt = songPromptEditor.getText().trim();
        if (prompt.isEmpty()) { setStatus("Enter a song prompt before requesting AI instrumental audio.", false); return; }
        const auto output = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("MAD BOY PRAKASH").getChildFile("AI Instrumentals")
            .getChildFile("BOSS1-MUSICGEN-" + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S") + ".wav");
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        setStatus("MusicGen downloads its model on first use. 30-second instrumental clip; model weights are non-commercial CC-BY-NC-4.0.");
        std::thread([safe, prompt, output]
        {
            juce::String report;
            const bool ok = Boss1MidiComposer::generateMusicGenInstrumental(prompt, "python", output,
                "facebook/musicgen-small", 30.0, report);
            juce::MessageManager::callAsync([safe, ok, report]
            {
                if (safe != nullptr) safe->setStatus(report, ok);
            });
        }).detach();
    };
    separateStemsButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser>("Choose audio to separate into stems", juce::File(), "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<MusicVidyaCreativeWorkspaceComponent> safe(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& chooser)
            {
                if (safe == nullptr || !chooser.getResult().existsAsFile()) return;
                const auto audio = chooser.getResult();
                const auto output = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                    .getChildFile("MAD BOY PRAKASH").getChildFile("Separated Stems");
                safe->setStatus("Demucs is running locally. Large recordings can take several minutes.");
                std::thread([safe, audio, output]
                {
                    juce::String report;
                    const bool ok = Boss1MidiComposer::separateAudioStems(audio, "python", output, "htdemucs", report);
                    juce::MessageManager::callAsync([safe, ok, report]
                    {
                        if (safe != nullptr) safe->setStatus(report, ok);
                    });
                }).detach();
            });
    };

    fullSongButton.onClick = [this]
    {
        CompositionBrief brief;
        brief.requestedKey = keyEditor.getText().trim();
        static const char* scales[] = { "major", "natural minor", "harmonic minor",
            "major pentatonic", "minor pentatonic", "melodic minor", "Hungarian minor",
            "Spanish", "Hindu", "Double harmonic", "Arabic", "Gregorian Dorian", "Jazz", "Blues" };
        brief.requestedScale = scales[juce::jlimit(0, 13, scaleChoice.getSelectedId() - 1)];
        const auto promptProfile = Boss1MidiComposer::analyseSongPrompt(songPromptEditor.getText());
        if (promptProfile.minorMood && scaleChoice.getSelectedId() == 1)
            brief.requestedScale = "natural minor";
        brief.tempoBpm = promptProfile.hasTempoSuggestion ? promptProfile.suggestedTempoBpm
            : ((bpmEditor.getText().getDoubleValue() == 100.0 && promptProfile.groove != "straight")
                ? promptProfile.suggestedTempoBpm : bpmEditor.getText().getDoubleValue());
        brief.tempoWasSpecified = brief.tempoBpm >= 20.0 && brief.tempoBpm <= 300.0;
        const int meter = meterChoice.getSelectedId();
        brief.meterNumerator = meter == 2 ? 3 : (meter == 3 ? 6 : (meter == 4 ? 7 : 4));
        brief.meterDenominator = meter == 3 || meter == 4 ? 8 : 4;
        brief.meterWasSpecified = true;
        brief.style = styleChoice.getText() == "General" ? promptProfile.inferredStyle : styleChoice.getText();
        brief.objective = songPromptEditor.getText().trim();
        SunoLikeSongSettings settings;
        settings.title = "BOSS1-" + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
        settings.prompt = songPromptEditor.getText().trim();
        settings.lyrics = songLyricsEditor.getText();
        settings.instrumentalOnly = settings.lyrics.trim().isEmpty();
        const auto directory = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("MAD BOY PRAKASH").getChildFile("Full Songs");
        const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
        int firstSeed = juce::Random::getSystemRandom().nextInt();
        if (firstSeed == 0) firstSeed = 1;
        juce::StringArray createdFiles;
        for (int take = 1; take <= 2; ++take)
        {
            auto takeSettings = settings;
            takeSettings.randomSeed = firstSeed + take - 1;
            const auto destination = directory.getChildFile("BOSS1-SONG-" + stamp
                + "-TAKE-" + juce::String(take) + ".mid");
            if (take == 1) lastGeneratedSongMidi = destination;
            juce::String report;
            int actualSeed = 0;
            if (!Boss1MidiComposer::renderFullSong(brief, takeSettings, destination, report, &actualSeed))
            {
                setStatus("Full-song take " + juce::String(take) + " failed: " + report, false);
                return;
            }
            auto* manifest = new juce::DynamicObject();
            manifest->setProperty("generator", "MAD BOY BOSS-1 Suno-inspired Song Program");
            manifest->setProperty("architecture", "symbolic hierarchical planner; no neural audio/vocal synthesis");
            manifest->setProperty("take", take);
            manifest->setProperty("seed", actualSeed);
            manifest->setProperty("title", settings.title + " Take " + juce::String(take));
            manifest->setProperty("prompt", settings.prompt);
            manifest->setProperty("lyrics", settings.lyrics);
            manifest->setProperty("instrumentalOnly", settings.instrumentalOnly);
            manifest->setProperty("key", brief.requestedKey);
            manifest->setProperty("scale", brief.requestedScale);
            manifest->setProperty("tempoBpm", brief.tempoBpm);
            manifest->setProperty("meterNumerator", brief.meterNumerator);
            manifest->setProperty("meterDenominator", brief.meterDenominator);
            manifest->setProperty("style", brief.style);
            manifest->setProperty("midiFile", destination.getFullPathName());
            manifest->setProperty("createdAt", juce::Time::getCurrentTime().toISO8601(true));
            destination.withFileExtension(".song.json").replaceWithText(
                juce::JSON::toString(juce::var(manifest), true));
            createdFiles.add(destination.getFullPathName());
        }
        setStatus("Created two alternate full-song MIDI takes: " + createdFiles.joinIntoString(" | ")
            + ". Render Instrumental WAV when ready; synthetic vocal guide is excluded from WAV.");
    };

    refreshPresets();
    refreshSources();
    statusLabel.setColour(juce::Label::textColourId, Theme::sky);
    addAndMakeVisible(statusLabel);
    knowledgeLabel.setText("KNOWLEDGE ENTRY / SOURCE EVIDENCE", juce::dontSendNotification);
    knowledgeLabel.setColour(juce::Label::textColourId, Theme::ice);
    addAndMakeVisible(knowledgeLabel);
    compositionLabel.setText("BOSS-1 COMPOSITION SETTINGS", juce::dontSendNotification);
    compositionLabel.setColour(juce::Label::textColourId, Theme::ice);
    addAndMakeVisible(compositionLabel);
    addAndMakeVisible(advancedPhraseButton);
    setSize(1040, 1100);
}

juce::String MusicVidyaCreativeWorkspaceComponent::selectedPresetId() const
{ const int i = presetChoice.getSelectedId() - 1; return i >= 0 && i < presetIds.size() ? presetIds[i] : juce::String(); }
juce::String MusicVidyaCreativeWorkspaceComponent::selectedListId() const
{ const int i = listChoice.getSelectedId() - 1; return i >= 0 && i < listIds.size() ? listIds[i] : juce::String(); }
juce::String MusicVidyaCreativeWorkspaceComponent::selectedEntryId() const
{ const int i = entryChoice.getSelectedId() - 1; return i >= 0 && i < entryIds.size() ? entryIds[i] : juce::String(); }
juce::String MusicVidyaCreativeWorkspaceComponent::selectedSourceId() const
{ const int i = sourceChoice.getSelectedId() - 1; return i >= 0 && i < sourceIds.size() ? sourceIds[i] : juce::String(); }

void MusicVidyaCreativeWorkspaceComponent::refreshPresets()
{
    const auto previous = selectedPresetId();
    presetChoice.clear(juce::dontSendNotification); presetIds.clear();
    for (const auto& p : officeRuntime.creativeLibrary().presets())
    { presetIds.add(p.id); presetChoice.addItem(p.name, presetIds.size()); }
    if (!presetIds.isEmpty())
    {
        const int index = juce::jmax(0, presetIds.indexOf(previous));
        presetChoice.setSelectedId(index + 1, juce::dontSendNotification);
    }
    refreshLists();
}
void MusicVidyaCreativeWorkspaceComponent::refreshLists()
{
    const auto previous = selectedListId();
    listChoice.clear(juce::dontSendNotification); listIds.clear();
    for (const auto& l : officeRuntime.creativeLibrary().lists())
        if (l.presetId == selectedPresetId()) { listIds.add(l.id); listChoice.addItem(l.name, listIds.size()); }
    if (!listIds.isEmpty())
    {
        const int index = juce::jmax(0, listIds.indexOf(previous));
        listChoice.setSelectedId(index + 1, juce::dontSendNotification);
    }
    refreshEntries();
}
void MusicVidyaCreativeWorkspaceComponent::refreshEntries()
{
    const auto previous = selectedEntryId();
    entryChoice.clear(juce::dontSendNotification); entryIds.clear();
    for (const auto& e : officeRuntime.creativeLibrary().entries())
        if (e.listId == selectedListId())
        {
            entryIds.add(e.id);
            const auto state = e.state == CreativeKnowledgeState::Approved ? "APPROVED"
                : (e.state == CreativeKnowledgeState::Rejected ? "REJECTED" : "CANDIDATE");
            entryChoice.addItem(e.title + " • " + state, entryIds.size());
        }
    if (!entryIds.isEmpty())
    {
        const int index = juce::jmax(0, entryIds.indexOf(previous));
        entryChoice.setSelectedId(index + 1, juce::dontSendNotification);
    }
    approveEntryButton.setEnabled(!entryIds.isEmpty());
    rejectEntryButton.setEnabled(!entryIds.isEmpty());
    deleteEntryButton.setEnabled(!entryIds.isEmpty());
    generateMidiButton.setEnabled(!selectedPresetId().isEmpty());
}
void MusicVidyaCreativeWorkspaceComponent::refreshSources()
{
    sourceChoice.clear(juce::dontSendNotification); sourceIds.clear();
    for (const auto& material : officeRuntime.learningSystem().materials())
    {
        sourceIds.add(material.id);
        sourceChoice.addItem(material.fileName + (material.deepResearchComplete ? " • researched" : " • source"), sourceIds.size());
    }
    if (!sourceIds.isEmpty()) sourceChoice.setSelectedId(1, juce::dontSendNotification);
}
void MusicVidyaCreativeWorkspaceComponent::setStatus(const juce::String& message, bool success)
{
    statusLabel.setColour(juce::Label::textColourId, success ? Theme::success : Theme::warning);
    statusLabel.setText(message, juce::dontSendNotification);
}
void MusicVidyaCreativeWorkspaceComponent::paint(juce::Graphics& g)
{
    g.fillAll(Theme::background);
    g.setColour(Theme::ice); g.setFont(juce::Font(18.0f));
    g.drawText("PRO VIDYA  /  KNOWLEDGE LIBRARY & CREATIVE STUDIO",
        getLocalBounds().removeFromTop(32).reduced(10, 0), juce::Justification::centredLeft);
}
void MusicVidyaCreativeWorkspaceComponent::resized()
{
    auto area = getLocalBounds().reduced(12); area.removeFromTop(34);
    auto row = area.removeFromTop(28);
    presetChoice.setBounds(row.removeFromLeft(230)); row.removeFromLeft(5);
    presetName.setBounds(row.removeFromLeft(180)); row.removeFromLeft(5);
    createPresetButton.setBounds(row.removeFromLeft(100)); row.removeFromLeft(4);
    renamePresetButton.setBounds(row.removeFromLeft(78)); row.removeFromLeft(4);
    duplicatePresetButton.setBounds(row.removeFromLeft(100)); row.removeFromLeft(4);
    deletePresetButton.setBounds(row.removeFromLeft(72));
    area.removeFromTop(5); row = area.removeFromTop(28);
    listChoice.setBounds(row.removeFromLeft(230)); row.removeFromLeft(5);
    listName.setBounds(row.removeFromLeft(180)); row.removeFromLeft(5);
    createListButton.setBounds(row.removeFromLeft(90)); row.removeFromLeft(4);
    renameListButton.setBounds(row.removeFromLeft(78)); row.removeFromLeft(4);
    duplicateListButton.setBounds(row.removeFromLeft(100)); row.removeFromLeft(4);
    deleteListButton.setBounds(row.removeFromLeft(72)); row.removeFromLeft(4);
    moveListButton.setBounds(row.removeFromLeft(130));
    area.removeFromTop(5); entryChoice.setBounds(area.removeFromTop(28));
    area.removeFromTop(4); knowledgeLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(3); entryTitle.setBounds(area.removeFromTop(26));
    area.removeFromTop(4); entryContent.setBounds(area.removeFromTop(170));
    area.removeFromTop(4); row = area.removeFromTop(28);
    sourceChoice.setBounds(row.removeFromLeft(300)); row.removeFromLeft(5);
    sourceReference.setBounds(row.removeFromLeft(300)); row.removeFromLeft(5);
    addEntryButton.setBounds(row.removeFromLeft(135));
    area.removeFromTop(4); row = area.removeFromTop(28);
    approveEntryButton.setBounds(row.removeFromLeft(90)); row.removeFromLeft(4);
    rejectEntryButton.setBounds(row.removeFromLeft(90)); row.removeFromLeft(4);
    deleteEntryButton.setBounds(row.removeFromLeft(115)); row.removeFromLeft(5);
    exportPresetButton.setBounds(row.removeFromLeft(125));
    area.removeFromTop(5); compositionLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(3); row = area.removeFromTop(28);
    keyEditor.setBounds(row.removeFromLeft(60)); row.removeFromLeft(5);
    scaleChoice.setBounds(row.removeFromLeft(170)); row.removeFromLeft(5);
    bpmEditor.setBounds(row.removeFromLeft(70)); row.removeFromLeft(5);
    meterChoice.setBounds(row.removeFromLeft(80)); row.removeFromLeft(8);
    styleChoice.setBounds(row.removeFromLeft(150)); row.removeFromLeft(8);
    generateMidiButton.setBounds(row.removeFromLeft(210));
    area.removeFromTop(4); row = area.removeFromTop(28);
    phraseCountChoice.setBounds(row.removeFromLeft(70)); row.removeFromLeft(5);
    arcModeChoice.setBounds(row.removeFromLeft(125)); row.removeFromLeft(5);
    pitchModeChoice.setBounds(row.removeFromLeft(110)); row.removeFromLeft(5);
    melodyModeChoice.setBounds(row.removeFromLeft(120)); row.removeFromLeft(5);
    motifModeChoice.setBounds(row.removeFromLeft(100)); row.removeFromLeft(8);
    advancedPhraseButton.setBounds(row.removeFromLeft(210)); row.removeFromLeft(8);
    virtualMotifButton.setBounds(row.removeFromLeft(220));
    area.removeFromTop(5); songPromptEditor.setBounds(area.removeFromTop(62));
    area.removeFromTop(4); songLyricsEditor.setBounds(area.removeFromTop(104));
    area.removeFromTop(4); fullSongButton.setBounds(area.removeFromTop(28));
    area.removeFromTop(4); row = area.removeFromTop(28);
    renderAudioButton.setBounds(row.removeFromLeft(180)); row.removeFromLeft(4);
    loadWaveformButton.setBounds(row.removeFromLeft(175)); row.removeFromLeft(4);
    replaceSectionButton.setBounds(row.removeFromLeft(180)); row.removeFromLeft(4);
    separateStemsButton.setBounds(row.removeFromLeft(170)); row.removeFromLeft(4);
    generateAiInstrumentalButton.setBounds(row.removeFromLeft(220));
    area.removeFromTop(4); waveformSelection.setBounds(area.removeFromTop(82));
    area.removeFromTop(4); row = area.removeFromTop(26);
    sectionStartEditor.setBounds(row.removeFromLeft(120)); row.removeFromLeft(6);
    sectionEndEditor.setBounds(row.removeFromLeft(120));
    area.removeFromTop(5); statusLabel.setBounds(area.removeFromTop(50));
}
}
