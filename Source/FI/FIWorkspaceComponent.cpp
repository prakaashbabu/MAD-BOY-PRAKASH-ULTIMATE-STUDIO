#include "FIWorkspaceComponent.h"
#include "../UI/Theme.h"
#include "FIPianoRollTools.h"
#include <memory>
#include <algorithm>
#include <cmath>
#include <vector>
namespace mbp::fi
{
class FIPianoRollComponent final : public juce::Component, private juce::Timer
{
public:
    FIPianoRollComponent(FITrackOffice& owner, FIRealtimeEngine& engine, float& tempoBpm, int& track)
        : fi(owner), realtime(engine), previewTempoBpm(tempoBpm), selectedTrack(track)
    {
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        audioFormats.registerBasicFormats();
        settingsButton.setButtonText("SETTINGS");
        settingsButton.setTooltip("Piano Roll colour settings");
        settingsButton.onClick = [this] { showColourSettings(); };
        settingsButton.setColour(juce::TextButton::buttonColourId, Theme::panelRaised);
        settingsButton.setColour(juce::TextButton::textColourOffId, Theme::ice);
        addAndMakeVisible(settingsButton);
        snapChoice.addItem("MAIN 1/8", 1);
        snapChoice.addItem("LINE 1/16", 2);
        snapChoice.addItem("CELL 1/32", 3);
        snapChoice.addItem("NONE", 4);
        snapChoice.addItem("1/4", 5);
        snapChoice.addItem("1/8", 6);
        snapChoice.addItem("1/16", 7);
        snapChoice.addItem("1/32", 8);
        snapChoice.addItem("TRIPLET", 9);
        snapChoice.addItem("BEAT", 10);
        snapChoice.addItem("BAR", 11);
        snapChoice.setSelectedId(1);
        snapChoice.setTooltip("Piano Roll note snap division");
        snapChoice.onChange = [this] { saveSettings(); };
        addAndMakeVisible(snapChoice);
        toolChoice.addItem("DRAW", 1);
        toolChoice.addItem("SELECT", 2);
        toolChoice.addItem("PAINT", 3);
        toolChoice.addItem("ERASE", 4);
        toolChoice.setSelectedId(1);
        toolChoice.setTooltip("Select Piano Roll editing tool");
        toolChoice.onChange = [this] { saveSettings(); };
        addAndMakeVisible(toolChoice);
        timeSignatureChoice.addItem("4/4", 1);
        timeSignatureChoice.addItem("3/4", 2);
        timeSignatureChoice.addItem("6/8", 3);
        timeSignatureChoice.addItem("5/4", 4);
        timeSignatureChoice.addItem("7/8", 5);
        timeSignatureChoice.setSelectedId(1);
        timeSignatureChoice.setTooltip("Time signature; four bars are shown");
        timeSignatureChoice.onChange = [this]
        {
            switch (timeSignatureChoice.getSelectedId())
            {
                case 2: case 3: beatsPerBar = 3.0; break;
                case 4: beatsPerBar = 5.0; break;
                case 5: beatsPerBar = 3.5; break;
                default: beatsPerBar = 4.0; break;
            }
            viewStartBeat = juce::jlimit(0.0, juce::jmax(0.0, visibleBeatCount() - viewportBeatSpan()), viewStartBeat);
            saveSettings();
            repaint();
        };
        addAndMakeVisible(timeSignatureChoice);
        zoomChoice.addItem("1x", 1); zoomChoice.addItem("2x", 2); zoomChoice.addItem("4x", 3);
        zoomChoice.setSelectedId(1);
        zoomChoice.setTooltip("Timeline zoom; Shift+mouse wheel pans horizontally");
        zoomChoice.onChange = [this]
        {
            const double centre = viewStartBeat + viewportBeatSpan() * 0.5;
            zoomFactor = zoomChoice.getSelectedId() == 3 ? 4.0 : zoomChoice.getSelectedId() == 2 ? 2.0 : 1.0;
            viewStartBeat = juce::jlimit(0.0, juce::jmax(0.0, visibleBeatCount() - viewportBeatSpan()),
                centre - viewportBeatSpan() * 0.5);
            saveSettings();
            repaint();
        };
        addAndMakeVisible(zoomChoice);
        toolsButton.setButtonText("TOOLS");
        toolsButton.setTooltip("Quantize, transpose, strum, arpeggiate, randomize, slice and glue");
        toolsButton.onClick = [this] { showEditingTools(); };
        addAndMakeVisible(toolsButton);
        playButton.setButtonText("PLAY");
        pauseButton.setButtonText("PAUSE");
        stopButton.setButtonText("STOP");
        for (auto* button : { &playButton, &pauseButton, &stopButton })
        {
            button->setColour(juce::TextButton::buttonColourId, Theme::panelRaised);
            button->setColour(juce::TextButton::textColourOffId, Theme::ice);
            addAndMakeVisible(*button);
        }
        playButton.onClick = [this]
        {
            if (playheadBeat >= visibleBeatCount()) playheadBeat = 0.0;
            previewPlaying = true;
            realtime.setPianoRollPreview(true, previewTempoBpm, playheadBeat);
            startTimerHz(30);
            repaint();
        };
        pauseButton.onClick = [this]
        {
            previewPlaying = false;
            realtime.setPianoRollPreview(false);
            stopTimer();
            repaint();
        };
        stopButton.onClick = [this]
        {
            previewPlaying = false;
            realtime.setPianoRollPreview(false);
            stopTimer();
            playheadBeat = 0.0;
            repaint();
        };
        loadSettings();
    }

    void resized() override
    {
        auto header = getLocalBounds().removeFromTop(headerHeight).reduced(2);
        settingsButton.setBounds(header.removeFromRight(76));
        toolsButton.setBounds(header.removeFromRight(54));
        timeSignatureChoice.setBounds(header.removeFromRight(54));
        zoomChoice.setBounds(header.removeFromRight(48));
        snapChoice.setBounds(header.removeFromRight(86));
        toolChoice.setBounds(header.removeFromRight(66));
        stopButton.setBounds(header.removeFromRight(48));
        pauseButton.setBounds(header.removeFromRight(58));
        playButton.setBounds(header.removeFromRight(52));
    }

    void timerCallback() override
    {
        bool needsRepaint = false;
        if (previewPlaying)
        {
            playheadBeat += (static_cast<double>(previewTempoBpm) / 60.0) / 30.0;
            if (playheadBeat >= visibleBeatCount())
            {
                playheadBeat = visibleBeatCount();
                previewPlaying = false;
                realtime.setPianoRollPreview(false);
            }
            repaint(getGridBounds());
            needsRepaint = true;
        }

        if (audioReferenceStatusExpiryMs != 0
            && static_cast<std::int32_t>(juce::Time::getMillisecondCounter() - audioReferenceStatusExpiryMs) >= 0)
        {
            audioReferenceStatus.clear();
            audioReferenceStatusExpiryMs = 0;
            needsRepaint = true;
        }

        if (!previewPlaying && audioReferenceStatusExpiryMs == 0)
            stopTimer();
        if (needsRepaint)
            repaint(getLocalBounds().removeFromBottom(20));
    }

    void showCmykEditor(const juce::String& title, int colourTarget)
    {
        auto* dialog = new juce::AlertWindow(title, "Enter CMYK percentages (0 to 100). The display converts CMYK to RGB.", juce::AlertWindow::NoIcon);
        const auto current = colourTarget == 0 ? noteColour
                           : colourTarget == 1 ? noteOutlineColour
                           : colourTarget == 2 ? backgroundColour : gridColour;
        const float r = current.getFloatRed(), g = current.getFloatGreen(), b = current.getFloatBlue();
        const float k = 1.0f - juce::jmax(r, juce::jmax(g, b));
        const float denominator = 1.0f - k;
        const int c = denominator <= 0.0001f ? 0 : juce::roundToInt((1.0f - r - k) / denominator * 100.0f);
        const int m = denominator <= 0.0001f ? 0 : juce::roundToInt((1.0f - g - k) / denominator * 100.0f);
        const int y = denominator <= 0.0001f ? 0 : juce::roundToInt((1.0f - b - k) / denominator * 100.0f);
        dialog->addTextEditor("cyan", juce::String(juce::jlimit(0, 100, c)), "Cyan (C)");
        dialog->addTextEditor("magenta", juce::String(juce::jlimit(0, 100, m)), "Magenta (M)");
        dialog->addTextEditor("yellow", juce::String(juce::jlimit(0, 100, y)), "Yellow (Y)");
        dialog->addTextEditor("black", juce::String(juce::roundToInt(k * 100.0f)), "Key / Black (K)");
        dialog->addButton("Apply", 1);
        dialog->addButton("Cancel", 0);
        dialog->enterModalState(true, juce::ModalCallbackFunction::create(
            [this, dialog, colourTarget](int result)
            {
                if (result != 1)
                    return;
                const float cyan = juce::jlimit(0, 100, dialog->getTextEditorContents("cyan").getIntValue()) / 100.0f;
                const float magenta = juce::jlimit(0, 100, dialog->getTextEditorContents("magenta").getIntValue()) / 100.0f;
                const float yellow = juce::jlimit(0, 100, dialog->getTextEditorContents("yellow").getIntValue()) / 100.0f;
                const float black = juce::jlimit(0, 100, dialog->getTextEditorContents("black").getIntValue()) / 100.0f;
                const auto converted = juce::Colour::fromFloatRGBA(
                    (1.0f - cyan) * (1.0f - black),
                    (1.0f - magenta) * (1.0f - black),
                    (1.0f - yellow) * (1.0f - black), 1.0f);
                if (colourTarget == 0) noteColour = converted;
                else if (colourTarget == 1) noteOutlineColour = converted;
                else if (colourTarget == 2) backgroundColour = converted;
                else gridColour = converted;
                saveSettings();
                repaint();
            }), true);
    }

    double selectedSnapInterval() const noexcept
    {
        switch (snapChoice.getSelectedId())
        {
            case 2: case 7: return 0.25;
            case 3: case 8: return 0.125;
            case 4: return 0.0;
            case 5: case 10: return 1.0;
            case 6: case 1: return 0.5;
            case 9: return 1.0 / 3.0;
            case 11: return beatsPerBar;
            default: return 0.5;
        }
    }

    double visibleBeatCount() const noexcept { return beatsPerBar * 4.0; }

    void showEditingTools()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("NOTE EDITING");
        menu.addItem(1, "Quantize to selected Snap");
        menu.addItem(2, "Transpose +12 semitones");
        menu.addItem(3, "Transpose -12 semitones");
        menu.addItem(4, "Strum chord (0.05 beat spread)");
        menu.addItem(5, "Arpeggiate Up");
        menu.addItem(6, "Arpeggiate Down");
        menu.addItem(7, "Randomize velocity / timing");
        menu.addItem(8, "Slice notes at Playhead");
        menu.addItem(9, "Glue adjacent notes (all pitches)");
        menu.addSeparator();
        menu.addSectionHeader("STAMP");
        menu.addItem(20, "Major chord at Playhead");
        menu.addItem(21, "Minor chord at Playhead");
        menu.addItem(22, "Major 7 chord at Playhead");
        menu.addItem(23, "Minor 7 chord at Playhead");
        menu.addItem(24, "Major scale at Playhead");
        menu.addItem(25, "Natural minor scale at Playhead");
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&toolsButton),
            [this](int result)
            {
                if (result == 0) return;
                auto notes = fi.getTrack(selectedTrack).notes;
                const double snap = selectedSnapInterval() > 0.0 ? selectedSnapInterval() : 0.5;
                switch (result)
                {
                    case 1:
                        FIPianoRollTools::quantizeToInterval(notes, selectedSnapInterval());
                        break;
                    case 2: FIPianoRollTools::transpose(notes, 12); break;
                    case 3: FIPianoRollTools::transpose(notes, -12); break;
                    case 4: FIPianoRollTools::strum(notes, 0.05); break;
                    case 5: FIPianoRollTools::arpeggiate(notes, snap, FIPianoRollTools::Arpeggio::Up); break;
                    case 6: FIPianoRollTools::arpeggiate(notes, snap, FIPianoRollTools::Arpeggio::Down); break;
                    case 7: FIPianoRollTools::randomize(notes, 8, 0.03, static_cast<std::uint32_t>(juce::Time::getMillisecondCounter())); break;
                    case 8: FIPianoRollTools::slice(notes, playheadBeat); break;
                    case 9:
                        for (int pitch = 0; pitch <= 127; ++pitch) FIPianoRollTools::glue(notes, pitch);
                        break;
                    case 20: case 21: case 22: case 23:
                    {
                        const auto chord = result == 20 ? FIPianoRollTools::Chord::Major
                            : result == 21 ? FIPianoRollTools::Chord::Minor
                            : result == 22 ? FIPianoRollTools::Chord::Major7 : FIPianoRollTools::Chord::Minor7;
                        const auto stamped = FIPianoRollTools::makeChord(60, chord, playheadBeat, snap);
                        notes.insert(notes.end(), stamped.begin(), stamped.end());
                        break;
                    }
                    case 24: case 25:
                    {
                        const std::vector<int> intervals = result == 24
                            ? std::vector<int>{ 0, 2, 4, 5, 7, 9, 11, 12 }
                            : std::vector<int>{ 0, 2, 3, 5, 7, 8, 10, 12 };
                        const auto stamped = FIPianoRollTools::makeScalePattern(60, intervals, playheadBeat, snap);
                        notes.insert(notes.end(), stamped.begin(), stamped.end());
                        break;
                    }
                    default: return;
                }
                if (notes.size() > FINoteSnapshot::maximumNotesPerTrack)
                    notes.resize(FINoteSnapshot::maximumNotesPerTrack);
                if (fi.setTrackNotes(selectedTrack, notes)) repaint();
            });
    }

    void showColourSettings()
    {
        juce::PopupMenu menu;
        menu.addItem(1, "Note Fill — Custom CMYK");
        menu.addItem(2, "Note Border — Custom CMYK");
        menu.addItem(3, "Background — Custom CMYK");
        menu.addItem(4, "Grid Lines — Custom CMYK");
        menu.addSeparator();
        menu.addItem(5, "Glow notes when Playhead touches", true, noteGlowEnabled);
        menu.addItem(6, "Animated light trail behind Playhead", true, playheadTrailEnabled);
        menu.addItem(7, "Show note names", true, noteNamesEnabled);
        menu.addItem(8, "Show ghost notes from other tracks", true, ghostNotesEnabled);
        menu.addItem(9, "Highlight C major scale", true, scaleHighlightEnabled);
        menu.addItem(10, "Note drop shadows", true, noteShadowsEnabled);
        menu.addSeparator();
        menu.addItem(11, "Load Audio Reference…");
        menu.addItem(12, "Show Background Waveform", !audioWaveform.empty(), waveformVisible);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&settingsButton),
            [this](int result)
            {
                if (result >= 1 && result <= 4)
                    showCmykEditor(result == 1 ? "Note Fill CMYK"
                                   : result == 2 ? "Note Border CMYK"
                                   : result == 3 ? "Background CMYK" : "Grid Lines CMYK", result - 1);
                else if (result == 5)
                {
                    noteGlowEnabled = !noteGlowEnabled;
                    saveSettings();
                    repaint();
                }
                else if (result == 6)
                {
                    playheadTrailEnabled = !playheadTrailEnabled;
                    saveSettings();
                    repaint();
                }
                else if (result == 7) { noteNamesEnabled = !noteNamesEnabled; saveSettings(); repaint(); }
                else if (result == 8) { ghostNotesEnabled = !ghostNotesEnabled; saveSettings(); repaint(); }
                else if (result == 9) { scaleHighlightEnabled = !scaleHighlightEnabled; saveSettings(); repaint(); }
                else if (result == 10) { noteShadowsEnabled = !noteShadowsEnabled; saveSettings(); repaint(); }
                else if (result == 11) chooseAudioReference();
                else if (result == 12 && !audioWaveform.empty())
                {
                    waveformVisible = !waveformVisible;
                    saveSettings();
                    repaint();
                }
            });
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();
        juce::ColourGradient canvasGradient(backgroundColour.brighter(0.10f), 0.0f, 0.0f,
            backgroundColour.darker(0.22f), 0.0f, static_cast<float>(getHeight()), false);
        g.setGradientFill(canvasGradient);
        g.fillRect(bounds);
        g.setColour(Theme::panelEdge.withAlpha(0.9f));
        g.drawRect(bounds, 1);

        auto header = bounds.removeFromTop(headerHeight);
        juce::ColourGradient headerGradient(Theme::panelRaised.brighter(0.12f), 0.0f,
            static_cast<float>(header.getY()), Theme::panel.darker(0.08f), 0.0f,
            static_cast<float>(header.getBottom()), false);
        g.setGradientFill(headerGradient);
        g.fillRect(header);
        g.setColour(Theme::warning.withAlpha(0.72f));
        g.fillRect(header.getX(), header.getBottom() - 1, header.getWidth(), 1);
        // The MIDI-FX plugin cannot enumerate FL Studio's downstream instrument plugins.
        // Show the track's explicitly assigned instrument label/name instead of inventing a VST identity.
        const auto& activeTrack = fi.getTrack(selectedTrack);
        juce::String targetName = activeTrack.instrumentLabel.isNotEmpty()
            ? activeTrack.instrumentLabel : activeTrack.name;
        if (targetName.isEmpty())
            targetName = "MAD BOY MIDI OUT";
        juce::String headerInfo = targetName + "  •  CH " + juce::String(activeTrack.midiChannel)
            + "  •  4 BARS  •  " + timeSignatureChoice.getText() + "  •  C3–B4  •  " + snapChoice.getText();
        g.setColour(Theme::warning.withAlpha(0.10f));
        g.fillRoundedRectangle(4.0f, 3.0f, 112.0f, 16.0f, 4.0f);
        g.setColour(Theme::warning.withAlpha(0.72f));
        g.drawRoundedRectangle(4.0f, 3.0f, 112.0f, 16.0f, 4.0f, 0.8f);
        g.setColour(Theme::text);
        g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
        g.drawText("MAD BOY PRAKASH", 7, 3, 106, 16, juce::Justification::centred);
        g.setColour(Theme::muted);
        g.setFont(10.0f);
        g.drawText(headerInfo, header.withTrimmedLeft(120).reduced(2, 0).withTrimmedRight(550),
                   juce::Justification::centredLeft);

        const auto grid = getGridBounds();
        if (grid.isEmpty())
            return;
        const float cellH = static_cast<float>(grid.getHeight()) / 24.0f;
        const double beatCount = visibleBeatCount();
        const double viewSpan = viewportBeatSpan();
        const double viewEnd = viewStartBeat + viewSpan;
        const double barLength = beatsPerBar;

        for (int row = 0; row < 24; ++row)
        {
            const int pitch = 71 - row;
            const int pitchClass = pitch % 12;
            const bool blackKey = pitchClass == 1 || pitchClass == 3 || pitchClass == 6
                               || pitchClass == 8 || pitchClass == 10;
            const int keyY = grid.getY() + juce::roundToInt(row * cellH);
            const bool inCMajor = pitchClass == 0 || pitchClass == 2 || pitchClass == 4
                || pitchClass == 5 || pitchClass == 7 || pitchClass == 9 || pitchClass == 11;
            g.setColour(blackKey ? Theme::panelRaised.darker(0.18f) : Theme::panel.darker(0.10f));
            g.fillRect(0, keyY, pitchGutter - 1, juce::jmax(1, juce::roundToInt(cellH) + 1));
            if (scaleHighlightEnabled && inCMajor)
            {
                g.setColour(Theme::sky.withAlpha(0.055f));
                g.fillRect(grid.getX(), keyY, grid.getWidth(), juce::jmax(1, juce::roundToInt(cellH)));
            }
            g.setColour(blackKey ? Theme::panelEdge.withAlpha(0.9f) : Theme::panelEdge.withAlpha(0.48f));
            g.drawHorizontalLine(keyY + juce::roundToInt(cellH), 2.0f, static_cast<float>(pitchGutter - 3));
            if (pitchClass == 0)
            {
                g.setColour(Theme::warning.withAlpha(0.72f));
                g.fillRect(pitchGutter - 3, keyY + 1, 2, juce::jmax(1, juce::roundToInt(cellH) - 2));
            }
            g.setColour(blackKey ? Theme::ice.withAlpha(0.78f) : Theme::muted);
            g.setFont(9.0f);
            g.drawText(juce::String(pitch), 2, grid.getY() + juce::roundToInt(row * cellH),
                       pitchGutter - 5, juce::jmax(1, juce::roundToInt(cellH)),
                       juce::Justification::centredRight);
        }

        // Four-bar ruler and beat divisions follow the selected time signature.
        auto ruler = juce::Rectangle<int>(pitchGutter, headerHeight, getWidth() - pitchGutter, rulerHeight);
        g.setColour(Theme::panelRaised);
        g.fillRect(ruler);
        const int firstBar = juce::jmax(0, static_cast<int>(std::floor(viewStartBeat / barLength)));
        const int lastBar = static_cast<int>(std::ceil(viewEnd / barLength));
        for (int bar = firstBar; bar <= lastBar; ++bar)
        {
            const double beat = bar * barLength;
            const int x = beatToX(beat, grid, viewStartBeat, viewSpan);
            g.setColour(Theme::warning.withAlpha(0.85f));
            g.drawVerticalLine(x, static_cast<float>(ruler.getY()), static_cast<float>(grid.getBottom()));
            if (beat >= viewStartBeat - 0.0001 && beat < viewEnd)
                g.drawText(juce::String(bar + 1), x + 3, ruler.getY(), 28, ruler.getHeight(),
                           juce::Justification::centredLeft);
        }
        const int firstBeat = juce::jmax(0, static_cast<int>(std::floor(viewStartBeat)));
        const int lastBeat = static_cast<int>(std::ceil(viewEnd));
        for (int beat = firstBeat; beat <= lastBeat; ++beat)
        {
            const int x = beatToX(static_cast<double>(beat), grid, viewStartBeat, viewSpan);
            const bool barLine = std::abs(std::fmod(static_cast<double>(beat), barLength)) < 0.0001;
            g.setColour(barLine ? gridColour : gridColour.withAlpha(0.52f));
            g.drawVerticalLine(x, static_cast<float>(grid.getY()), static_cast<float>(grid.getBottom()));
        }
        for (const auto& marker : timeMarkers)
        {
            if (marker.beat < viewStartBeat || marker.beat > viewEnd) continue;
            const int x = beatToX(marker.beat, grid, viewStartBeat, viewSpan);
            g.setColour(Theme::success.withAlpha(0.9f));
            g.drawVerticalLine(x, static_cast<float>(ruler.getY()), static_cast<float>(grid.getBottom()));
            g.drawText(marker.label, x + 3, ruler.getY(), 70, ruler.getHeight(), juce::Justification::centredLeft);
        }
        for (int row = 0; row <= 24; ++row)
        {
            g.setColour(row % 12 == 0 ? gridColour : gridColour.withAlpha(0.30f));
            const int y = grid.getY() + juce::roundToInt(row * cellH);
            g.drawHorizontalLine(y, static_cast<float>(grid.getX()), static_cast<float>(grid.getRight()));
        }

        if (waveformVisible && !audioWaveform.empty() && audioReferenceDurationSeconds > 0.0)
        {
            const double bpm = juce::jlimit(30.0, 300.0, static_cast<double>(previewTempoBpm));
            const float centreY = static_cast<float>(grid.getCentreY());
            const float amplitudeScale = static_cast<float>(grid.getHeight()) * 0.43f;
            juce::Path waveformPath;
            for (int x = grid.getX(); x < grid.getRight(); ++x)
            {
                const double beat = viewStartBeat + (static_cast<double>(x - grid.getX()) / juce::jmax(1, grid.getWidth())) * viewSpan;
                const auto index = FIPianoRollTools::waveformPeakIndex(beat, bpm,
                    audioReferenceDurationSeconds, static_cast<int>(audioWaveform.size()));
                const float peak = juce::jlimit(0.0f, 1.0f, audioWaveform[static_cast<size_t>(index)]);
                const float halfHeight = peak * amplitudeScale;
                waveformPath.startNewSubPath(static_cast<float>(x), centreY - halfHeight);
                waveformPath.lineTo(static_cast<float>(x), centreY + halfHeight);
            }
            g.setColour(Theme::sky.withAlpha(0.17f));
            g.strokePath(waveformPath, juce::PathStrokeType(1.0f));
        }

        if (ghostNotesEnabled)
        {
            for (int ghostTrack = 0; ghostTrack < FITrackOffice::maximumTracks; ++ghostTrack)
            {
                if (ghostTrack == selectedTrack) continue;
                const auto& ghost = fi.getTrack(ghostTrack);
                if (!ghost.active || !ghost.notes.size()) continue;
                for (const auto& ghostNote : ghost.notes)
                {
                    if (ghostNote.note < 48 || ghostNote.note > 71 || !std::isfinite(ghostNote.startBeat)
                        || !std::isfinite(ghostNote.lengthBeats) || ghostNote.startBeat < 0.0
                        || ghostNote.lengthBeats <= 0.0 || ghostNote.startBeat >= beatCount
                        || ghostNote.startBeat + ghostNote.lengthBeats <= viewStartBeat) continue;
                    const double ghostStart = juce::jmax(ghostNote.startBeat, viewStartBeat);
                    const double ghostEnd = juce::jmin(ghostNote.startBeat + ghostNote.lengthBeats, viewEnd);
                    const float gx = static_cast<float>(beatToX(ghostStart, grid, viewStartBeat, viewSpan)) + 1.0f;
                    const float gy = static_cast<float>(grid.getY()) + (71 - ghostNote.note) * cellH + 1.0f;
                    const float gw = juce::jmax(1.0f, static_cast<float>(
                        (ghostEnd - ghostStart) / viewSpan) * grid.getWidth() - 2.0f);
                    g.setColour(Theme::muted.withAlpha(0.20f));
                    g.fillRoundedRectangle(gx, gy, gw, juce::jmax(1.0f, cellH - 2.0f), 2.0f);
                }
            }
        }

        const auto& displayedNotes = hasPendingEdit ? editingNotes : fi.getTrack(selectedTrack).notes;
        for (size_t noteIndex = 0; noteIndex < displayedNotes.size(); ++noteIndex)
        {
            const auto& note = displayedNotes[noteIndex];
            const bool noteSelected = std::find(selectedNoteIndices.begin(), selectedNoteIndices.end(),
                static_cast<int>(noteIndex)) != selectedNoteIndices.end();
            if (note.note < 48 || note.note > 71 || !std::isfinite(note.startBeat)
                || !std::isfinite(note.lengthBeats) || note.startBeat < 0.0 || note.lengthBeats <= 0.0)
                continue;
            if (note.startBeat >= beatCount || note.startBeat + note.lengthBeats <= viewStartBeat) continue;
            const int row = 71 - note.note;
            const double noteViewStart = juce::jmax(note.startBeat, viewStartBeat);
            const double noteViewEnd = juce::jmin(note.startBeat + note.lengthBeats, viewEnd);
            const float x = static_cast<float>(beatToX(noteViewStart, grid, viewStartBeat, viewSpan)) + 1.0f;
            const float y = static_cast<float>(grid.getY()) + row * cellH + 1.0f;
            const float width = juce::jmax(1.0f,
                static_cast<float>((noteViewEnd - noteViewStart) / viewSpan) * grid.getWidth() - 2.0f);
            const float height = juce::jmax(1.0f, cellH - 2.0f);
            const bool playheadTouchesNote = previewPlaying && playheadBeat >= note.startBeat
                && playheadBeat < note.startBeat + note.lengthBeats;
            if (noteShadowsEnabled)
            {
                g.setColour(juce::Colours::black.withAlpha(0.32f));
                g.fillRoundedRectangle(x + 1.5f, y + 2.0f, width, height, 3.0f);
            }
            if (noteGlowEnabled && playheadTouchesNote)
            {
                g.setColour(juce::Colour(0xff78eaff).withAlpha(0.14f));
                g.fillRoundedRectangle(x - 5.0f, y - 5.0f, width + 10.0f, height + 10.0f, 6.0f);
                g.setColour(juce::Colour(0xff78eaff).withAlpha(0.30f));
                g.drawRoundedRectangle(x - 2.5f, y - 2.5f, width + 5.0f, height + 5.0f, 5.0f, 2.0f);
            }
            juce::ColourGradient noteGradient(noteColour.brighter(0.24f), x, y,
                noteColour.darker(0.20f), x, y + height, false);
            noteGradient.addColour(0.55, noteColour);
            g.setGradientFill(noteGradient);
            g.fillRoundedRectangle(x, y, width, height, 3.0f);
            g.setColour(noteSelected ? Theme::warning : noteOutlineColour.withAlpha(0.92f));
            g.drawRoundedRectangle(x, y, width, height, 3.0f, noteSelected ? 2.0f : 1.0f);
            if (width > 26.0f)
            {
                g.setColour(Theme::panel);
                g.setFont(9.0f);
                const auto noteLabel = noteNamesEnabled
                    ? juce::MidiMessage::getMidiNoteName(note.note, true, false, 3)
                    : juce::String(note.velocity);
                g.drawText(noteLabel, juce::roundToInt(x + 3.0f),
                           juce::roundToInt(y), juce::jmax(1, juce::roundToInt(width - 6.0f)),
                           juce::roundToInt(height), juce::Justification::centredLeft);
            }
        }

        if (playheadBeat >= viewStartBeat && playheadBeat <= viewEnd)
        {
            const float playheadX = static_cast<float>(beatToX(playheadBeat, grid, viewStartBeat, viewSpan));
            if (playheadTrailEnabled && previewPlaying)
            {
                const float trailWidth = juce::jmin(64.0f, playheadX - static_cast<float>(grid.getX()));
                if (trailWidth > 1.0f)
                {
                    juce::ColourGradient trail(juce::Colour(0xff78eaff).withAlpha(0.0f),
                        playheadX - trailWidth, 0.0f,
                        juce::Colour(0xff78eaff).withAlpha(0.17f), playheadX, 0.0f, false);
                    g.setGradientFill(trail);
                    g.fillRect(juce::Rectangle<float>(playheadX - trailWidth,
                        static_cast<float>(grid.getY()), trailWidth,
                        static_cast<float>(grid.getHeight())));
                    const float shimmerX = playheadX - 7.0f - static_cast<float>(std::fmod(playheadBeat * 13.0, 12.0));
                    g.setColour(juce::Colour(0xffd9fbff).withAlpha(0.22f));
                    g.drawVerticalLine(juce::roundToInt(shimmerX), static_cast<float>(grid.getY() + 2),
                                       static_cast<float>(grid.getBottom() - 2));
                }
            }
            g.setColour(juce::Colour(0xffffd166).withAlpha(0.95f));
            g.drawLine(playheadX, static_cast<float>(grid.getY()), playheadX,
                       static_cast<float>(grid.getBottom()), 2.0f);
            g.setColour(juce::Colour(0xffffd166));
            juce::Path playheadTip;
            playheadTip.startNewSubPath(playheadX - 4.0f, static_cast<float>(grid.getY()));
            playheadTip.lineTo(playheadX + 4.0f, static_cast<float>(grid.getY()));
            playheadTip.lineTo(playheadX, static_cast<float>(grid.getY() + 7));
            playheadTip.closeSubPath();
            g.fillPath(playheadTip);
        }

        if (selectedTrack >= 0 && fi.getTrack(selectedTrack).locked)
        {
            auto lockBadge = getLocalBounds().removeFromTop(headerHeight).removeFromRight(62);
            g.setColour(Theme::panelEdge);
            g.fillRect(lockBadge);
            g.setColour(Theme::ice);
            g.drawText("LOCKED", lockBadge, juce::Justification::centred);
        }

        auto statusArea = getLocalBounds().removeFromBottom(20).reduced(7, 1);
        if (audioReferenceLoading || audioReferenceStatus.isNotEmpty())
        {
            const auto statusText = audioReferenceLoading
                ? juce::String("AUDIO REFERENCE  •  LOADING…") : audioReferenceStatus;
            const auto statusColour = audioReferenceLoading ? Theme::sky
                : (audioReferenceStatus.startsWithIgnoreCase("Audio reference loaded")
                    ? Theme::success : Theme::warning);
            g.setColour(Theme::panel.darker(0.12f).withAlpha(0.96f));
            g.fillRoundedRectangle(statusArea.toFloat(), 4.0f);
            g.setColour(statusColour.withAlpha(0.95f));
            g.setFont(9.5f);
            g.drawText(statusText, statusArea, juce::Justification::centredLeft, true);
        }
        else if (audioReferencePath.isNotEmpty())
        {
            g.setColour(Theme::muted);
            g.setFont(9.0f);
            g.drawText("AUDIO  •  " + juce::File(audioReferencePath).getFileName(),
                statusArea, juce::Justification::centredLeft, true);
        }
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        const auto grid = getGridBounds();
        const auto rulerBounds = juce::Rectangle<int>(pitchGutter, headerHeight, getWidth() - pitchGutter, rulerHeight);
        if (rulerBounds.contains(event.getPosition()) && event.mods.isRightButtonDown())
        {
            const double markerBeat = positionToBeat(event.x, grid, viewStartBeat, viewportBeatSpan());
            auto nearest = timeMarkers.end();
            double nearestDistance = 0.20;
            for (auto it = timeMarkers.begin(); it != timeMarkers.end(); ++it)
            {
                const double distance = std::abs(it->beat - markerBeat);
                if (distance < nearestDistance) { nearestDistance = distance; nearest = it; }
            }
            juce::PopupMenu markerMenu;
            markerMenu.addSectionHeader("ARRANGEMENT MARKERS");
            markerMenu.addItem(1, "Add Bar / Section Marker");
            markerMenu.addItem(2, "Add Key Marker");
            markerMenu.addItem(3, "Add Time Signature Marker");
            const int nearestIndex = nearest == timeMarkers.end() ? -1
                : static_cast<int>(std::distance(timeMarkers.begin(), nearest));
            if (nearestIndex >= 0)
            {
                markerMenu.addSeparator();
                markerMenu.addItem(4, "Edit nearby marker label");
                markerMenu.addItem(5, "Remove nearby marker");
            }
            markerMenu.showMenuAsync(juce::PopupMenu::Options(),
                [this, markerBeat, nearestIndex](int result)
                {
                    if (result >= 1 && result <= 3 && timeMarkers.size() < 64)
                    {
                        const auto suggested = result == 1 ? juce::String("SECTION")
                            : result == 2 ? juce::String("KEY C") : juce::String("TIME 4/4");
                        timeMarkers.push_back({ markerBeat, suggested });
                        std::stable_sort(timeMarkers.begin(), timeMarkers.end(),
                            [](const TimeMarker& a, const TimeMarker& b) { return a.beat < b.beat; });
                        int addedIndex = -1;
                        for (int i = static_cast<int>(timeMarkers.size()) - 1; i >= 0; --i)
                            if (std::abs(timeMarkers[static_cast<size_t>(i)].beat - markerBeat) < 0.0001
                                && timeMarkers[static_cast<size_t>(i)].label == suggested) { addedIndex = i; break; }
                        if (addedIndex >= 0) showMarkerLabelEditor(addedIndex, suggested);
                        saveSettings();
                    }
                    else if ((result == 4 || result == 5) && nearestIndex >= 0
                        && nearestIndex < static_cast<int>(timeMarkers.size()))
                    {
                        if (result == 4) showMarkerLabelEditor(nearestIndex, timeMarkers[static_cast<size_t>(nearestIndex)].label);
                        else { timeMarkers.erase(timeMarkers.begin() + nearestIndex); saveSettings(); repaint(); }
                    }
                });
            return;
        }
        const auto& track = fi.getTrack(selectedTrack);
        if (selectedTrack < 0 || !track.active || track.locked)
            return;
        if (!grid.contains(event.getPosition()))
            return;

        const double rawBeat = positionToBeat(event.x, grid, viewStartBeat, viewportBeatSpan());
        const double snap = selectedSnapInterval();
        const double beat = juce::jlimit(0.0, juce::jmax(0.0, visibleBeatCount() - (snap > 0.0 ? snap : 0.0625)),
            snap > 0.0 ? std::round(rawBeat / snap) * snap : rawBeat);
        const int pitch = positionToPitch(event.y, grid);
        auto notes = track.notes;
        auto found = notes.end();

        // Search back-to-front so overlapping notes select the visually topmost note.
        for (auto it = notes.end(); it != notes.begin();)
        {
            --it;
            if (it->note != pitch || !std::isfinite(it->startBeat)
                || !std::isfinite(it->lengthBeats) || it->startBeat < 0.0
                || it->lengthBeats <= 0.0)
                continue;
            if (beat >= it->startBeat && beat < it->startBeat + it->lengthBeats)
            {
                found = it;
                break;
            }
        }

        if (event.mods.isRightButtonDown() || toolChoice.getSelectedId() == 4)
        {
            if (found != notes.end())
            {
                notes.erase(found);
                selectedNoteIndices.clear();
                fi.setTrackNotes(selectedTrack, notes);
                repaint();
            }
            return;
        }
        if (event.mods.isCommandDown() || event.mods.isCtrlDown())
        {
            if (found != notes.end())
            {
                const int index = static_cast<int>(std::distance(notes.begin(), found));
                const auto selected = std::find(selectedNoteIndices.begin(), selectedNoteIndices.end(), index);
                if (selected == selectedNoteIndices.end()) selectedNoteIndices.push_back(index);
                else selectedNoteIndices.erase(selected);
                repaint();
            }
            return;
        }
        if (toolChoice.getSelectedId() == 2 && found == notes.end())
            return;

        originalNotes = notes;
        dragStartBeat = beat;
        dragStartPitch = pitch;
        if (found != notes.end())
        {
            selectedNoteIndex = static_cast<int>(std::distance(notes.begin(), found));
            if (std::find(selectedNoteIndices.begin(), selectedNoteIndices.end(), selectedNoteIndex)
                == selectedNoteIndices.end())
            {
                selectedNoteIndices.clear();
                selectedNoteIndices.push_back(selectedNoteIndex);
            }
            const auto& note = *found;
            const float noteRight = static_cast<float>(beatToX(note.startBeat + note.lengthBeats, grid,
                viewStartBeat, viewportBeatSpan()));
            const float cellWidth = static_cast<float>(grid.getWidth()) / 32.0f;
            const float resizeZone = juce::jmax(6.0f, cellWidth * 0.22f);
            dragMode = event.x >= noteRight - resizeZone ? DragMode::Resize : DragMode::Move;
            originalNoteStartBeat = note.startBeat;
        }
        else
        {
            if (notes.size() >= FINoteSnapshot::maximumNotesPerTrack)
            {
                originalNotes.clear();
                return;
            }
            const double initialLength = std::min(snap > 0.0 ? snap : 0.5,
                juce::jmax(0.0625, visibleBeatCount() - beat));
            notes.push_back({ pitch, 96, beat, initialLength });
            selectedNoteIndex = static_cast<int>(notes.size()) - 1;
            selectedNoteIndices.clear();
            selectedNoteIndices.push_back(selectedNoteIndex);
            dragMode = DragMode::Create;
            originalNoteStartBeat = beat;
        }

        editingNotes = std::move(notes);
        hasPendingEdit = true;
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!hasPendingEdit || selectedNoteIndex < 0
            || selectedNoteIndex >= static_cast<int>(editingNotes.size()))
            return;

        const auto grid = getGridBounds();
        const double rawBeat = positionToBeat(event.x, grid, viewStartBeat, viewportBeatSpan());
        const double snap = selectedSnapInterval();
        const double currentBeat = snap > 0.0 ? std::max(0.0, std::round(rawBeat / snap) * snap) : rawBeat;
        auto& note = editingNotes[static_cast<size_t>(selectedNoteIndex)];
        if (dragMode == DragMode::Move)
        {
            const double deltaBeat = currentBeat - dragStartBeat;
            const int deltaPitch = positionToPitch(event.y, grid) - dragStartPitch;
            for (const int index : selectedNoteIndices)
            {
                if (index < 0 || index >= static_cast<int>(editingNotes.size())
                    || index >= static_cast<int>(originalNotes.size())) continue;
                auto& selectedNote = editingNotes[static_cast<size_t>(index)];
                const auto& original = originalNotes[static_cast<size_t>(index)];
                selectedNote.startBeat = juce::jlimit(0.0,
                    juce::jmax(0.0, visibleBeatCount() - selectedNote.lengthBeats),
                    original.startBeat + deltaBeat);
                if (snap > 0.0) selectedNote.startBeat = std::round(selectedNote.startBeat / snap) * snap;
                selectedNote.note = juce::jlimit(0, 127, original.note + deltaPitch);
            }
        }
        else
        {
            const double start = dragMode == DragMode::Create ? dragStartBeat : originalNoteStartBeat;
            const double quantum = snap > 0.0 ? snap : 0.0625;
            note.lengthBeats = juce::jmax(quantum, currentBeat - start + quantum);
            note.lengthBeats = std::min(note.lengthBeats, visibleBeatCount() - start);
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (!hasPendingEdit)
            return;
        hasPendingEdit = false;
        bool changed = editingNotes.size() != originalNotes.size();
        for (size_t i = 0; !changed && i < editingNotes.size(); ++i)
        {
            const auto& a = editingNotes[i];
            const auto& b = originalNotes[i];
            changed = a.note != b.note || a.velocity != b.velocity
                || a.startBeat != b.startBeat || a.lengthBeats != b.lengthBeats;
        }
        if (changed)
            fi.setTrackNotes(selectedTrack, editingNotes);
        originalNotes.clear();
        editingNotes.clear();
        selectedNoteIndex = -1;
        dragMode = DragMode::None;
        repaint();
    }

    ~FIPianoRollComponent() override
    {
        saveSettings();
        realtime.setPianoRollPreview(false);
    }

private:
    juce::File getSettingsFile() const
    {
        auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("MAD BOY PRAKASH").getChildFile("PianoRoll");
        directory.createDirectory();
        return directory.getChildFile("settings.json");
    }

    void saveSettings() const
    {
        juce::DynamicObject::Ptr root = new juce::DynamicObject();
        root->setProperty("version", 1);
        root->setProperty("snap", snapChoice.getSelectedId());
        root->setProperty("tool", toolChoice.getSelectedId());
        root->setProperty("timeSignature", timeSignatureChoice.getSelectedId());
        root->setProperty("zoom", zoomFactor);
        root->setProperty("viewStartBeat", viewStartBeat);
        root->setProperty("noteGlow", noteGlowEnabled);
        root->setProperty("playheadTrail", playheadTrailEnabled);
        root->setProperty("noteNames", noteNamesEnabled);
        root->setProperty("ghostNotes", ghostNotesEnabled);
        root->setProperty("scaleHighlight", scaleHighlightEnabled);
        root->setProperty("noteShadows", noteShadowsEnabled);
        root->setProperty("waveformVisible", waveformVisible);
        root->setProperty("audioReferencePath", audioReferencePath);
        root->setProperty("noteColour", static_cast<juce::int64>(noteColour.getARGB()));
        root->setProperty("noteOutlineColour", static_cast<juce::int64>(noteOutlineColour.getARGB()));
        root->setProperty("backgroundColour", static_cast<juce::int64>(backgroundColour.getARGB()));
        root->setProperty("gridColour", static_cast<juce::int64>(gridColour.getARGB()));
        juce::Array<juce::var> markers;
        for (const auto& marker : timeMarkers)
        {
            juce::DynamicObject::Ptr item = new juce::DynamicObject();
            item->setProperty("beat", marker.beat);
            item->setProperty("label", marker.label);
            markers.add(juce::var(item.get()));
        }
        root->setProperty("markers", markers);
        getSettingsFile().replaceWithText(juce::JSON::toString(juce::var(root.get()), true));
    }

    void loadSettings()
    {
        const auto file = getSettingsFile();
        if (!file.existsAsFile()) return;
        const auto parsed = juce::JSON::parse(file);
        auto* root = parsed.getDynamicObject();
        if (root == nullptr) return;
        const auto getInt = [root](const juce::Identifier& key, int fallback)
            { return root->hasProperty(key) ? static_cast<int>(root->getProperty(key)) : fallback; };
        const auto getBool = [root](const juce::Identifier& key, bool fallback)
            { return root->hasProperty(key) ? static_cast<bool>(root->getProperty(key)) : fallback; };
        snapChoice.setSelectedId(juce::jlimit(1, 11, getInt("snap", 1)), juce::dontSendNotification);
        toolChoice.setSelectedId(juce::jlimit(1, 4, getInt("tool", 1)), juce::dontSendNotification);
        timeSignatureChoice.setSelectedId(juce::jlimit(1, 5, getInt("timeSignature", 1)), juce::dontSendNotification);
        switch (timeSignatureChoice.getSelectedId())
        {
            case 2: case 3: beatsPerBar = 3.0; break;
            case 4: beatsPerBar = 5.0; break;
            case 5: beatsPerBar = 3.5; break;
            default: beatsPerBar = 4.0; break;
        }
        zoomFactor = juce::jlimit(1.0, 4.0, root->hasProperty("zoom")
            ? static_cast<double>(root->getProperty("zoom")) : 1.0);
        zoomChoice.setSelectedId(zoomFactor >= 3.5 ? 3 : zoomFactor >= 1.5 ? 2 : 1, juce::dontSendNotification);
        viewStartBeat = juce::jlimit(0.0, juce::jmax(0.0, visibleBeatCount() - viewportBeatSpan()),
            (root->hasProperty("viewStartBeat")
                ? static_cast<double>(root->getProperty("viewStartBeat")) : 0.0));
        noteGlowEnabled = getBool("noteGlow", false);
        playheadTrailEnabled = getBool("playheadTrail", true);
        noteNamesEnabled = getBool("noteNames", false);
        ghostNotesEnabled = getBool("ghostNotes", false);
        scaleHighlightEnabled = getBool("scaleHighlight", false);
        noteShadowsEnabled = getBool("noteShadows", true);
        waveformVisible = getBool("waveformVisible", false);
        audioReferencePath = root->getProperty("audioReferencePath").toString();
        if (audioReferencePath.isNotEmpty())
        {
            const juce::File referenceFile(audioReferencePath);
            if (referenceFile.existsAsFile())
                loadAudioReferenceAsync(referenceFile, false, false);
            else
            {
                waveformVisible = false;
                audioReferencePath.clear();
            }
        }
        const auto restoreColour = [root](const juce::Identifier& key, juce::Colour fallback)
        {
            return root->hasProperty(key)
                ? juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(root->getProperty(key))))
                : fallback;
        };
        noteColour = restoreColour("noteColour", noteColour);
        noteOutlineColour = restoreColour("noteOutlineColour", noteOutlineColour);
        backgroundColour = restoreColour("backgroundColour", backgroundColour);
        gridColour = restoreColour("gridColour", gridColour);
        timeMarkers.clear();
        const auto markerArray = root->getProperty("markers");
        if (auto* array = markerArray.getArray())
        {
            for (const auto& value : *array)
            {
                auto* item = value.getDynamicObject();
                if (item == nullptr || timeMarkers.size() >= 64) continue;
                const double beat = static_cast<double>(item->getProperty("beat"));
                const auto label = item->getProperty("label").toString().trim();
                if (std::isfinite(beat) && beat >= 0.0 && beat <= 4096.0 && label.isNotEmpty())
                    timeMarkers.push_back({ beat, label.substring(0, 48) });
            }
        }
        std::stable_sort(timeMarkers.begin(), timeMarkers.end(),
            [](const TimeMarker& a, const TimeMarker& b) { return a.beat < b.beat; });
        repaint();
    }

    void showMarkerLabelEditor(int markerIndex, const juce::String& initialLabel)
    {
        if (markerIndex < 0 || markerIndex >= static_cast<int>(timeMarkers.size())) return;
        auto* dialog = new juce::AlertWindow("Edit Arrangement Marker",
            "Enter a short marker label (for example: CHORUS, KEY D, TIME 6/8).", juce::AlertWindow::NoIcon);
        dialog->addTextEditor("label", initialLabel, "Marker label");
        dialog->addButton("Save", 1);
        dialog->addButton("Cancel", 0);
        dialog->enterModalState(true, juce::ModalCallbackFunction::create(
            [this, dialog, markerIndex](int result)
            {
                if (result == 1 && markerIndex >= 0 && markerIndex < static_cast<int>(timeMarkers.size()))
                {
                    const auto label = dialog->getTextEditorContents("label").trim().substring(0, 48);
                    if (label.isNotEmpty()) timeMarkers[static_cast<size_t>(markerIndex)].label = label;
                    saveSettings();
                    repaint();
                }
            }), true);
    }
    struct WaveformLoadResult
    {
        std::vector<float> peaks;
        double durationSeconds = 0.0;
        juce::String error;
        bool truncated = false;
        bool succeeded() const noexcept { return !peaks.empty() && durationSeconds > 0.0 && error.isEmpty(); }
    };

    static WaveformLoadResult decodeAudioReference(const juce::File& file)
    {
        WaveformLoadResult result;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr)
        {
            result.error = "This audio format could not be opened.";
            return result;
        }
        if (reader->numChannels == 0 || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        {
            result.error = "The audio file has no readable audio samples.";
            return result;
        }

        constexpr int peakCount = 4096;
        constexpr int blockSize = 8192;
        constexpr double maximumSeconds = 600.0;
        const auto sampleLimit = juce::jmin(reader->lengthInSamples,
            static_cast<juce::int64>(reader->sampleRate * maximumSeconds));
        result.truncated = sampleLimit < reader->lengthInSamples;
        result.peaks.assign(static_cast<size_t>(peakCount), 0.0f);
        juce::AudioBuffer<float> block(juce::jmin(2, static_cast<int>(reader->numChannels)), blockSize);
        for (juce::int64 offset = 0; offset < sampleLimit; offset += blockSize)
        {
            const int count = static_cast<int>(juce::jmin(static_cast<juce::int64>(blockSize), sampleLimit - offset));
            block.clear();
            if (!reader->read(&block, 0, count, offset, true, reader->numChannels > 1))
            {
                result.peaks.clear();
                result.error = "The audio file could not be read completely.";
                return result;
            }
            FIPianoRollTools::accumulateWaveformPeaks(result.peaks, block, count, offset, sampleLimit);
        }
        result.durationSeconds = static_cast<double>(sampleLimit) / reader->sampleRate;
        return result;
    }

    void loadAudioReferenceAsync(const juce::File& file, bool showErrors, bool rememberPath)
    {
        if (!file.existsAsFile())
            return;
        const auto requestId = ++audioLoadGeneration;
        audioReferenceLoading = true;
        audioReferenceStatus.clear();
        audioReferenceStatusExpiryMs = 0;
        if (!isTimerRunning())
            startTimerHz(30);
        repaint();
        juce::Component::SafePointer<FIPianoRollComponent> safeThis(this);
        juce::Thread::launch([safeThis, file, showErrors, rememberPath, requestId]
        {
            auto result = decodeAudioReference(file);
            juce::MessageManager::callAsync([safeThis, result = std::move(result), file,
                                             showErrors, rememberPath, requestId]() mutable
            {
                if (safeThis == nullptr || safeThis->audioLoadGeneration != requestId)
                    return;
                safeThis->audioReferenceLoading = false;
                if (!result.succeeded())
                {
                    safeThis->audioWaveform.clear();
                    safeThis->audioReferenceDurationSeconds = 0.0;
                    safeThis->waveformVisible = false;
                    safeThis->audioReferencePath.clear();
                    safeThis->setAudioReferenceStatus("Audio reference error: " + result.error);
                    safeThis->saveSettings();
                    if (showErrors)
                        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                            "Audio reference", result.error);
                }
                else
                {
                    safeThis->audioWaveform = std::move(result.peaks);
                    safeThis->audioReferenceDurationSeconds = result.durationSeconds;
                    safeThis->audioReferencePath = file.getFullPathName();
                    safeThis->waveformVisible = true;
                    if (rememberPath)
                        safeThis->saveSettings();
                    if (result.truncated)
                        safeThis->setAudioReferenceStatus("Waveform uses the first 10 minutes of the selected audio.");
                    else
                        safeThis->setAudioReferenceStatus("Audio reference loaded: " + file.getFileName());
                }
                safeThis->repaint();
            });
        });
    }

    void setAudioReferenceStatus(const juce::String& message)
    {
        audioReferenceStatus = message;
        audioReferenceStatusExpiryMs = juce::Time::getMillisecondCounter() + 7000u;
        if (!isTimerRunning())
            startTimerHz(30);
        repaint(getLocalBounds().removeFromBottom(20));
    }

    void chooseAudioReference()
    {
        audioReferenceChooser = std::make_unique<juce::FileChooser>(
            "Choose audio reference for Piano Roll waveform", juce::File{},
            "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        audioReferenceChooser->launchAsync(juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();
                if (file.existsAsFile())
                    loadAudioReferenceAsync(file, true, true);
            });
    }

    static constexpr int headerHeight = 40;
    static constexpr int rulerHeight = 18;
    static constexpr int pitchGutter = 36;
    juce::TextButton settingsButton, playButton, pauseButton, stopButton, toolsButton;
    juce::AudioFormatManager audioFormats;
    std::unique_ptr<juce::FileChooser> audioReferenceChooser;
    std::vector<float> audioWaveform;
    juce::String audioReferencePath, audioReferenceStatus;
    double audioReferenceDurationSeconds = 0.0;
    std::uint64_t audioLoadGeneration = 0;
    std::uint32_t audioReferenceStatusExpiryMs = 0;
    bool audioReferenceLoading = false;
    bool waveformVisible = false;
    juce::ComboBox snapChoice, timeSignatureChoice, toolChoice, zoomChoice;
    struct TimeMarker { double beat = 0.0; juce::String label; };
    std::vector<TimeMarker> timeMarkers;
    double zoomFactor = 1.0;
    double viewStartBeat = 0.0;
    double beatsPerBar = 4.0;
    bool previewPlaying = false;
    double playheadBeat = 0.0;
    bool noteGlowEnabled = false;
    bool playheadTrailEnabled = true;
    bool noteNamesEnabled = false;
    bool ghostNotesEnabled = false;
    bool scaleHighlightEnabled = false;
    bool noteShadowsEnabled = true;
    juce::Colour noteColour { Theme::sky };
    juce::Colour noteOutlineColour { Theme::ice };
    juce::Colour backgroundColour { Theme::panel };
    juce::Colour gridColour { Theme::panelEdge };

    juce::Rectangle<int> getGridBounds() const
    {
        return getLocalBounds().withTrimmedTop(headerHeight + rulerHeight).withTrimmedLeft(pitchGutter);
    }

    double viewportBeatSpan() const noexcept { return visibleBeatCount() / zoomFactor; }

    static int beatToX(double beat, juce::Rectangle<int> grid, double startBeat, double span) noexcept
    {
        return grid.getX() + juce::roundToInt((beat - startBeat) * grid.getWidth() / juce::jmax(0.0001, span));
    }

    static double positionToBeat(int x, juce::Rectangle<int> grid, double startBeat, double span)
    {
        return juce::jlimit(startBeat, startBeat + span,
            startBeat + static_cast<double>(x - grid.getX()) * span / juce::jmax(1, grid.getWidth()));
    }

    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override
    {
        const double span = viewportBeatSpan();
        if (event.mods.isShiftDown())
            viewStartBeat = juce::jlimit(0.0, juce::jmax(0.0, visibleBeatCount() - span),
                viewStartBeat + wheel.deltaY * span * 0.5);
        else
        {
            const double centre = viewStartBeat + span * 0.5;
            zoomFactor = juce::jlimit(1.0, 4.0, zoomFactor * (wheel.deltaY > 0.0f ? 1.25 : 0.8));
            const double newSpan = viewportBeatSpan();
            viewStartBeat = juce::jlimit(0.0, juce::jmax(0.0, visibleBeatCount() - newSpan),
                centre - newSpan * 0.5);
            zoomChoice.setSelectedId(zoomFactor >= 3.5 ? 3 : zoomFactor >= 1.5 ? 2 : 1,
                                     juce::dontSendNotification);
        }
        saveSettings();
        repaint();
    }

    static int positionToPitch(int y, juce::Rectangle<int> grid)
    {
        const int row = juce::jlimit(0, 23, static_cast<int>(
            (y - grid.getY()) * 24.0 / juce::jmax(1, grid.getHeight())));
        return 71 - row;
    }

    FITrackOffice& fi;
    FIRealtimeEngine& realtime;
    float& previewTempoBpm;
    int& selectedTrack;
    enum class DragMode { None, Create, Move, Resize };
    std::vector<FITrackOffice::NoteEvent> originalNotes, editingNotes;
    std::vector<int> selectedNoteIndices;
    int selectedNoteIndex = -1;
    double dragStartBeat = 0.0;
    int dragStartPitch = 60;
    double originalNoteStartBeat = 0.0;
    DragMode dragMode = DragMode::None;
    bool hasPendingEdit = false;
};

FIWorkspaceComponent::FIWorkspaceComponent(FITrackOffice& owner, FIRealtimeEngine& engine, office::Boss2IntelligentCore& intelligentCore)
    : fi(owner), realtime(engine), boss2(intelligentCore)
{
    for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
        trackChoice.addItem("COMPOSITION SLOT " + juce::String(i + 1), i + 1);
    trackChoice.onChange = [this] { selectedTrack = trackChoice.getSelectedId() - 1; refresh(); };
    addAndMakeVisible(trackChoice);

    referenceChoice.addItem("VOCAL / MAIN MELODY", 1);
    referenceChoice.addItem("EXTERNAL MIDI", 2);
    referenceChoice.setSelectedId(1);
    referenceChoice.onChange = [this]
    {
        if (referenceChoice.getSelectedId() == 1)
            fi.useVocalMainMelodyReference();
        else
        {
            midiChooser = std::make_unique<juce::FileChooser>("Select external MIDI reference", juce::File{}, "*.mid;*.midi");
            midiChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& chooser)
                {
                    const auto file = chooser.getResult();
                    if (file.existsAsFile() && fi.setExternalMidiReference(file))
                        status.setText("External MIDI reference selected: " + file.getFileName(), juce::dontSendNotification);
                    else
                        referenceChoice.setSelectedId(1, juce::dontSendNotification);
                    refresh();
                });
        }
        refresh();
    };
    addAndMakeVisible(referenceChoice);
    for (int section=0; section<FIRealtimeEngine::sectionCount; ++section)
        sectionChoice.addItem(FIRealtimeEngine::getSectionName(section), section+1);
    sectionChoice.setSelectedId(1);
    sectionChoice.onChange=[this]{realtime.setActiveSection(sectionChoice.getSelectedId()-1);refresh();};
    addAndMakeVisible(sectionChoice);
    sectionBars.setSliderStyle(juce::Slider::LinearHorizontal);
    sectionBars.setRange(1,64,1);
    sectionBars.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22);
    sectionBars.setTooltip("Section length in bars");
    sectionBars.onValueChange=[this]{realtime.setSectionBars(realtime.getActiveSection(),(int)sectionBars.getValue());};
    addAndMakeVisible(sectionBars);
    tempo.setSliderStyle(juce::Slider::LinearHorizontal);
    tempo.setRange(30.0, 300.0, 1.0);
    tempo.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
    tempo.setTextValueSuffix(" BPM");
    tempo.onValueChange = [this] {
        selectedParameters.tempoBpm = static_cast<float>(tempo.getValue());
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(tempo);
    rootNote.setSliderStyle(juce::Slider::LinearHorizontal); rootNote.setRange(0,127,1); rootNote.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); rootNote.setTooltip("MIDI root note");
    velocity.setSliderStyle(juce::Slider::LinearHorizontal); velocity.setRange(1,127,1); velocity.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); velocity.setTooltip("MIDI velocity");
    gate.setSliderStyle(juce::Slider::LinearHorizontal); gate.setRange(0.10,1.0,0.01); gate.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); gate.setTooltip("Note gate length");
    auto updateGenerator = [this] { const auto& t=fi.getTrack(selectedTrack); realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan); };
    rootNote.onValueChange=[this,updateGenerator]{selectedParameters.rootNote=(int)rootNote.getValue();updateGenerator();};
    velocity.onValueChange=[this,updateGenerator]{selectedParameters.velocity=(int)velocity.getValue();updateGenerator();};
    gate.onValueChange=[this,updateGenerator]{selectedParameters.gate=(float)gate.getValue();updateGenerator();};
    addAndMakeVisible(rootNote); addAndMakeVisible(velocity); addAndMakeVisible(gate);
    divisionChoice.addItem("1/4",1); divisionChoice.addItem("1/8",2); divisionChoice.addItem("1/16",4);
    divisionChoice.onChange=[this,updateGenerator]{selectedParameters.stepDivision=divisionChoice.getSelectedId();updateGenerator();};
    addAndMakeVisible(divisionChoice);
    volume.setSliderStyle(juce::Slider::LinearHorizontal);
    volume.setRange(0.0, 1.0, 0.01);
    volume.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
    pan.setSliderStyle(juce::Slider::LinearHorizontal);
    pan.setRange(-1.0, 1.0, 0.01);
    pan.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
    volume.onValueChange = [this] { fi.setTrackVolumePan(selectedTrack, (float) volume.getValue(), (float) pan.getValue()); const auto& t=fi.getTrack(selectedTrack); realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan); };
    pan.onValueChange = [this] { fi.setTrackVolumePan(selectedTrack, (float) volume.getValue(), (float) pan.getValue()); const auto& t=fi.getTrack(selectedTrack); realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan); };
    addAndMakeVisible(volume); addAndMakeVisible(pan);
    scaleChoice.addItem("MAJOR", 1); scaleChoice.addItem("NATURAL MINOR", 2);
    scaleChoice.onChange = [this] {
        selectedParameters.scale = scaleChoice.getSelectedId() == 2 ? 1 : 0;
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(scaleChoice);
    generatorEnabled.setClickingTogglesState(true);
    generatorEnabled.onClick = [this] {
        selectedParameters.enabled = generatorEnabled.getToggleState();
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(generatorEnabled);
    for (int i = 0; i < 16; ++i) {
        auto& b = stepButtons[(size_t)i];
        b.setButtonText(juce::String(i + 1)); b.setClickingTogglesState(true);
        b.onClick = [this, i] {
            selectedParameters.stepMask = static_cast<std::uint16_t>(selectedParameters.stepMask ^ (1u << i));
            const auto& t = fi.getTrack(selectedTrack);
            realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
        };
        addAndMakeVisible(b);
    }
        addAndMakeVisible(addTrack); addAndMakeVisible(duplicate);
    addAndMakeVisible(recreate); addAndMakeVisible(regenerate); addAndMakeVisible(approveApply);
    addAndMakeVisible(mute); addAndMakeVisible(solo); addAndMakeVisible(lock); addAndMakeVisible(undo);
    addTrack.onClick = [this]
    {
        const int id = fi.createTrack("Instrument " + juce::String(fi.compositionTrackCount() + 1), (fi.compositionTrackCount() % 16) + 1);
        if (id >= 0) { selectedTrack = id; refresh(); }
    };
    duplicate.onClick = [this]
    {
        const int id = fi.duplicateTrack(selectedTrack);
        if (id >= 0) { selectedTrack = id; refresh(); }
    };
    recreate.onClick = [this]
    {
        const auto task = fi.requestTrackWork(selectedTrack, FITrackOffice::Operation::Recreate);
        status.setText(task.isNotEmpty() ? "BOSS-2 assigned RE-CREATE to BOSS-1. Awaiting BOSS-2 review." :
            "Request rejected: track is inactive or locked.", juce::dontSendNotification);
    };
    regenerate.onClick = [this]
    {
        const auto task = fi.requestTrackWork(selectedTrack, FITrackOffice::Operation::Regenerate);
        status.setText(task.isNotEmpty() ? "BOSS-2 assigned RE-GENERATE to BOSS-1. Awaiting BOSS-2 review." :
            "Request rejected: track is inactive or locked.", juce::dontSendNotification);
    };
    approveApply.onClick = [this]
    {
        if (fi.pendingRequests().empty()) { status.setText("No pending BOSS-1 proposal.", juce::dontSendNotification); return; }
        const auto taskId = fi.pendingRequests().back().taskId;
        const bool applied = fi.approveAndApplyComposerResult(taskId, "Approved by user in FI Workspace.");
        status.setText(applied ? "BOSS-2 approved and applied BOSS-1 MIDI notes." :
            "Result not ready or rejected; check BOSS-2 task report.", juce::dontSendNotification);
        refresh();
    };
    mute.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackMute(selectedTrack,!t.muted); refresh(); };
    solo.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackSolo(selectedTrack,!t.solo); refresh(); };
    lock.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackLock(selectedTrack,!t.locked); refresh(); };
    undo.onClick = [this] { status.setText(fi.undoTrack(selectedTrack) ? "Previous track version restored." : "No unlocked history version available.", juce::dontSendNotification); refresh(); };

    pianoRoll = std::make_unique<FIPianoRollComponent>(fi, realtime, selectedParameters.tempoBpm, selectedTrack);
    addAndMakeVisible(*pianoRoll);
    pianoRoll->setVisible(false);
    pianoRollToggle.onClick = [this] { pianoRollVisible = !pianoRollVisible; refresh(); };
    addAndMakeVisible(pianoRollToggle);
    exportMidi.onClick = [this]
    {
        midiExportChooser = std::make_unique<juce::FileChooser>("Export selected FI track as MIDI",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                .getChildFile(fi.getTrack(selectedTrack).name + ".mid"), "*.mid");
        midiExportChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto destination = chooser.getResult();
                const bool ok = destination != juce::File() && fi.exportTrackMidiFile(selectedTrack, destination);
                status.setText(ok ? "MIDI exported: " + destination.getFileName()
                    : "MIDI export cancelled or rejected; existing files are not overwritten.", juce::dontSendNotification);
            });
    };
    addAndMakeVisible(exportMidi);
    exportAllMidi.onClick = [this]
    {
        midiExportChooser = std::make_unique<juce::FileChooser>("Export all FI composition tracks as one multi-track MIDI",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("MAD_BOY_FI_Multitrack.mid"), "*.mid");
        midiExportChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto destination=chooser.getResult();
                const bool ok=destination!=juce::File()&&fi.exportAllTracksMidiFile(destination);
                status.setText(ok?"Multi-track MIDI exported: "+destination.getFileName()
                    :"Multi-track export cancelled or rejected; no note data or destination already exists.",juce::dontSendNotification);
            });
    };
    addAndMakeVisible(exportAllMidi);
    status.setColour(juce::Label::textColourId, Theme::sky);
    status.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(status);
    padSelectionStatus.setColour(juce::Label::textColourId, Theme::sky);
    padSelectionStatus.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(padSelectionStatus);
    padLayerChoice.addItem("LOW", 1);
    padLayerChoice.addItem("MID", 2);
    padLayerChoice.addItem("HIGH", 3);
    padLayerChoice.addItem("FX", 4);
    padLayerChoice.onChange = [this]
    {
        if (selectedPad < 0) return;
        auto pad = fi.getPercussionPad(selectedPad);
        if (pad.locked) return;
        pad.layer = static_cast<FITrackOffice::PadLayer>(padLayerChoice.getSelectedId() - 1);
        if (fi.setPercussionPad(selectedPad, pad))
            realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
        refresh();
    };
    addAndMakeVisible(padLayerChoice);
    padVelocity.setSliderStyle(juce::Slider::LinearHorizontal);
    padVelocity.setRange(1, 127, 1);
    padVelocity.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 20);
    padVelocity.setTooltip("Selected percussion pad MIDI velocity");
    padVelocity.onValueChange = [this]
    {
        if (selectedPad < 0) return;
        auto pad = fi.getPercussionPad(selectedPad);
        if (pad.locked) return;
        pad.velocity = static_cast<int>(padVelocity.getValue());
        if (fi.setPercussionPad(selectedPad, pad))
            realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
    };
    addAndMakeVisible(padVelocity);
    padLockToggle.onClick = [this]
    {
        if (selectedPad < 0) return;
        const auto& pad = fi.getPercussionPad(selectedPad);
        fi.setPercussionPadLock(selectedPad, !pad.locked);
        refresh();
    };
    addAndMakeVisible(padLockToggle);
    for (int step = 0; step < 16; ++step)
    {
        auto& button = padStepButtons[static_cast<size_t>(step)];
        button.setButtonText(juce::String(step + 1));
        button.setClickingTogglesState(false);
        button.onClick = [this, step]
        {
            if (selectedPad < 0) return;
            auto pad = fi.getPercussionPad(selectedPad);
            if (pad.locked) return;
            pad.stepMask = static_cast<std::uint16_t>(pad.stepMask ^ (1u << step));
            if (fi.setPercussionPad(selectedPad, pad))
                realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
            refresh();
        };
        addAndMakeVisible(button);
    }

    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setButtonText((i < 10 ? "LOW " : (i < 20 ? "MID " : (i < 30 ? "HIGH " : "FX "))) + juce::String((i % 10) + 1));
        button.setClickingTogglesState(false);
        button.onClick = [this, i]
        {
            selectedPad = i;
            auto pad = fi.getPercussionPad(i);
            if (pad.locked) { status.setText("Pad is locked.", juce::dontSendNotification); return; }
            pad.enabled = !pad.enabled;
            fi.setPercussionPad(i, pad);
            realtime.setPad(i, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
            refresh();
        };
        addAndMakeVisible(button);
    }
    boss2DashboardToggle.onClick = [this]
    {
        boss2DashboardVisible = !boss2DashboardVisible;
        setDashboardVisibility();
        resized();
        refresh();
    };
    addAndMakeVisible(boss2DashboardToggle);

    taskAssigneeChoice.addItem("BOSS-1 Composer", static_cast<int>(office::MemberId::Boss1Composer) + 1);
    taskAssigneeChoice.addItem("BOSS-3 R&D", static_cast<int>(office::MemberId::Boss3Research) + 1);
    taskAssigneeChoice.addItem("Chamber Assistant", static_cast<int>(office::MemberId::ChamberAssistant) + 1);
    taskAssigneeChoice.setSelectedId(static_cast<int>(office::MemberId::Boss1Composer) + 1);
    addAndMakeVisible(taskAssigneeChoice);
    taskPriorityChoice.addItem("LOW", static_cast<int>(office::TaskPriority::Low) + 1);
    taskPriorityChoice.addItem("NORMAL", static_cast<int>(office::TaskPriority::Normal) + 1);
    taskPriorityChoice.addItem("HIGH", static_cast<int>(office::TaskPriority::High) + 1);
    taskPriorityChoice.addItem("CRITICAL", static_cast<int>(office::TaskPriority::Critical) + 1);
    taskPriorityChoice.setSelectedId(static_cast<int>(office::TaskPriority::Normal) + 1);
    addAndMakeVisible(taskPriorityChoice);
    taskTitleEditor.setTextToShowWhenEmpty("Work order title", Theme::muted);
    taskTitleEditor.setMultiLine(false);
    addAndMakeVisible(taskTitleEditor);
    taskInstructionsEditor.setTextToShowWhenEmpty("BOSS-2 instructions, requirements and expected deliverable", Theme::muted);
    taskInstructionsEditor.setMultiLine(true);
    taskInstructionsEditor.setReturnKeyStartsNewLine(true);
    addAndMakeVisible(taskInstructionsEditor);
    boss2TaskChoice.onChange = [this]
    {
        const int selected = boss2TaskChoice.getSelectedId() - 1;
        if (selected >= 0 && selected < static_cast<int>(boss2.tasks().size()))
            selectedBoss2TaskId = boss2.tasks()[static_cast<size_t>(selected)].taskId;
        showSelectedBoss2Task();
    };
    addAndMakeVisible(boss2TaskChoice);
    taskReportViewer.setMultiLine(true);
    taskReportViewer.setReadOnly(true);
    taskReportViewer.setScrollbarsShown(true);
    taskReportViewer.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    taskReportViewer.setColour(juce::TextEditor::textColourId, Theme::text);
    addAndMakeVisible(taskReportViewer);
    taskReviewNoteEditor.setMultiLine(true);
    taskReviewNoteEditor.setReturnKeyStartsNewLine(true);
    taskReviewNoteEditor.setTextToShowWhenEmpty("BOSS-2 review note / revision instructions", Theme::muted);
    addAndMakeVisible(taskReviewNoteEditor);
    officeDashboardStatus.setColour(juce::Label::textColourId, Theme::sky);
    officeDashboardStatus.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(officeDashboardStatus);

    createOfficeTask.onClick = [this]
    {
        const auto title = taskTitleEditor.getText().trim();
        const auto instructions = taskInstructionsEditor.getText().trim();
        if (title.isEmpty() || instructions.isEmpty())
        {
            officeDashboardStatus.setText("Enter both a title and complete instructions.", juce::dontSendNotification);
            return;
        }
        const auto assignee = static_cast<office::MemberId>(taskAssigneeChoice.getSelectedId() - 1);
        const auto priority = static_cast<office::TaskPriority>(taskPriorityChoice.getSelectedId() - 1);
        selectedBoss2TaskId = boss2.delegateTask(assignee, title, instructions, priority);
        officeDashboardStatus.setText(selectedBoss2TaskId.isNotEmpty()
            ? "BOSS-2 created and dispatched the work order." : "BOSS-2 rejected the work order.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(createOfficeTask);
    refreshOfficeTasks.onClick = [this] { boss2.collectReports(); refreshBoss2Dashboard(); };
    addAndMakeVisible(refreshOfficeTasks);
    approveOfficeTask.onClick = [this]
    {
        const auto note = taskReviewNoteEditor.getText().trim();
        const bool ok = boss2.reviewTask(selectedBoss2TaskId, true, note);
        officeDashboardStatus.setText(ok ? "BOSS-2 approved the selected task." : "Task is not awaiting review.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(approveOfficeTask);
    reviseOfficeTask.onClick = [this]
    {
        const auto note = taskReviewNoteEditor.getText().trim();
        const bool ok = boss2.reviewTask(selectedBoss2TaskId, false, note);
        officeDashboardStatus.setText(ok ? "Revision instructions sent to the assignee." : "Enter a revision note for a task awaiting review.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(reviseOfficeTask);
    retryOfficeTask.onClick = [this]
    {
        const bool ok = boss2.retryTask(selectedBoss2TaskId);
        officeDashboardStatus.setText(ok ? "BOSS-2 redispatched the task." : "Only failed or revision tasks can be retried.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(retryOfficeTask);
    cancelOfficeTask.onClick = [this]
    {
        const bool ok = boss2.cancelTask(selectedBoss2TaskId, taskReviewNoteEditor.getText().trim().isNotEmpty()
            ? taskReviewNoteEditor.getText().trim() : "Cancelled by user in BOSS-2 dashboard.");
        officeDashboardStatus.setText(ok ? "BOSS-2 cancelled the selected task." : "Task cannot be cancelled in its current state.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(cancelOfficeTask);
    requestOfficeTaskStatus.onClick = [this]
    {
        const bool ok = boss2.requestTaskStatus(selectedBoss2TaskId);
        officeDashboardStatus.setText(ok ? "Status request sent to the assignee." : "Status request is unavailable for this task.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(requestOfficeTaskStatus);
    applyApprovedOfficeTask.onClick = [this]
    {
        const bool ok = fi.applyApprovedArrangementReport(selectedBoss2TaskId);
        officeDashboardStatus.setText(ok ? "Approved BOSS-1 arrangement applied to FI." : "Selected task has no applicable approved arrangement.", juce::dontSendNotification);
        refresh();
    };
    addAndMakeVisible(applyApprovedOfficeTask);

    refreshBoss2Dashboard();
    setDashboardVisibility();
    refresh();
    startTimerHz(3);
}

FIWorkspaceComponent::~FIWorkspaceComponent() = default;

void FIWorkspaceComponent::setDashboardVisibility()
{
    const bool showComposition = !boss2DashboardVisible;
    juce::Component* compositionComponents[] = { &trackChoice, &referenceChoice, &addTrack,
        &duplicate, &recreate, &regenerate, &approveApply, &mute, &solo, &lock, &undo,
        &sectionChoice, &sectionBars, &tempo, &rootNote, &velocity, &gate, &divisionChoice,
        &volume, &pan, &scaleChoice, &generatorEnabled, &pianoRollToggle, &exportMidi,
        &exportAllMidi, &status, &padLayerChoice, &padVelocity, &padLockToggle, &padSelectionStatus };
    for (auto* component : compositionComponents)
        component->setVisible(showComposition);
    for (auto& button : stepButtons) button.setVisible(showComposition);
    for (auto& button : padStepButtons) button.setVisible(showComposition);
    for (auto& button : padButtons) button.setVisible(showComposition && !pianoRollVisible);
    if (pianoRoll != nullptr) pianoRoll->setVisible(showComposition && pianoRollVisible);

    const bool showDashboard = boss2DashboardVisible;
    juce::Component* dashboardComponents[] = { &taskAssigneeChoice, &taskPriorityChoice,
        &taskTitleEditor, &taskInstructionsEditor, &boss2TaskChoice, &taskReportViewer,
        &taskReviewNoteEditor, &createOfficeTask, &refreshOfficeTasks, &approveOfficeTask,
        &reviseOfficeTask, &retryOfficeTask, &cancelOfficeTask, &requestOfficeTaskStatus,
        &applyApprovedOfficeTask, &officeDashboardStatus };
    for (auto* component : dashboardComponents)
        component->setVisible(showDashboard);
    boss2DashboardToggle.setButtonText(showDashboard ? "BACK TO FI COMPOSITION" : "BOSS-2 DASHBOARD");
}

void FIWorkspaceComponent::showSelectedBoss2Task()
{
    const auto* task = boss2.findTask(selectedBoss2TaskId);
    if (task == nullptr)
    {
        taskReportViewer.clear();
        officeDashboardStatus.setText("No BOSS-2 task selected.", juce::dontSendNotification);
        approveOfficeTask.setEnabled(false);
        reviseOfficeTask.setEnabled(false);
        retryOfficeTask.setEnabled(false);
        cancelOfficeTask.setEnabled(false);
        requestOfficeTaskStatus.setEnabled(false);
        applyApprovedOfficeTask.setEnabled(false);
        return;
    }

    juce::String assignee;
    switch (task->assignee)
    {
        case office::MemberId::Boss1Composer: assignee = "BOSS-1 Composer"; break;
        case office::MemberId::Boss2IntelligentCore: assignee = "BOSS-2"; break;
        case office::MemberId::Boss3Research: assignee = "BOSS-3 R&D"; break;
        case office::MemberId::ChamberAssistant: assignee = "Chamber Assistant"; break;
    }
    juce::String state;
    switch (task->status)
    {
        case office::TaskStatus::Dispatched: state = "DISPATCHED"; break;
        case office::TaskStatus::Blocked: state = "BLOCKED"; break;
        case office::TaskStatus::AwaitingReview: state = "AWAITING REVIEW"; break;
        case office::TaskStatus::Approved: state = "APPROVED"; break;
        case office::TaskStatus::NeedsRevision: state = "NEEDS REVISION"; break;
        case office::TaskStatus::Failed: state = "FAILED"; break;
        case office::TaskStatus::Cancelled: state = "CANCELLED"; break;
    }
    juce::String report;
    report << "TASK: " << task->title << "\nASSIGNEE: " << assignee << "\nSTATUS: " << state
           << "\nPRIORITY: " << static_cast<int>(task->priority) << "\nTASK ID: " << task->taskId
           << "\n\nINSTRUCTIONS\n" << task->instructions
           << "\n\nLATEST STATUS\n" << task->latestStatusUpdate
           << "\n\nREPORT\n" << task->latestReport
           << (task->reviewNote.isNotEmpty() ? "\n\nREVIEW NOTE\n" + task->reviewNote : juce::String())
           << (task->failureReason.isNotEmpty() ? "\n\nFAILURE\n" + task->failureReason : juce::String());
    taskReportViewer.setText(report, false);
    officeDashboardStatus.setText("Selected: " + state + "  •  " + assignee, juce::dontSendNotification);
    const bool awaiting = task->status == office::TaskStatus::AwaitingReview;
    approveOfficeTask.setEnabled(awaiting);
    reviseOfficeTask.setEnabled(awaiting);
    retryOfficeTask.setEnabled(task->status == office::TaskStatus::Failed
        || task->status == office::TaskStatus::NeedsRevision);
    cancelOfficeTask.setEnabled(task->status != office::TaskStatus::Approved
        && task->status != office::TaskStatus::Cancelled && task->status != office::TaskStatus::Failed);
    requestOfficeTaskStatus.setEnabled(task->status == office::TaskStatus::Dispatched
        || task->status == office::TaskStatus::NeedsRevision);
    applyApprovedOfficeTask.setEnabled(task->status == office::TaskStatus::Approved
        && task->latestReport.contains("ARRANGEMENT_ROLE_DATA_V1"));
}

void FIWorkspaceComponent::refreshBoss2Dashboard()
{
    juce::String signature;
    for (const auto& task : boss2.tasks())
        signature << task.taskId << ":" << static_cast<int>(task.status) << ":"
                  << task.latestReport.hashCode64() << ":" << task.latestStatusUpdate.hashCode64()
                  << ":" << task.reviewNote.hashCode64() << ":" << task.failureReason.hashCode64() << "\n";
    if (signature == lastBoss2DashboardSignature)
        return;
    lastBoss2DashboardSignature = signature;

    const auto previousId = selectedBoss2TaskId;
    boss2TaskChoice.clear(juce::dontSendNotification);
    int itemId = 1;
    int selectedId = 0;
    for (const auto& task : boss2.tasks())
    {
        juce::String state;
        switch (task.status)
        {
            case office::TaskStatus::Dispatched: state = "DISPATCHED"; break;
            case office::TaskStatus::Blocked: state = "BLOCKED"; break;
            case office::TaskStatus::AwaitingReview: state = "REVIEW"; break;
            case office::TaskStatus::Approved: state = "APPROVED"; break;
            case office::TaskStatus::NeedsRevision: state = "REVISION"; break;
            case office::TaskStatus::Failed: state = "FAILED"; break;
            case office::TaskStatus::Cancelled: state = "CANCELLED"; break;
        }
        boss2TaskChoice.addItem(state + "  •  " + task.title.substring(0, 52), itemId);
        if (task.taskId == previousId) selectedId = itemId;
        ++itemId;
    }
    if (selectedId == 0 && !boss2.tasks().empty())
    {
        selectedId = static_cast<int>(boss2.tasks().size());
        selectedBoss2TaskId = boss2.tasks().back().taskId;
    }
    boss2TaskChoice.setSelectedId(selectedId, juce::dontSendNotification);
    if (boss2.tasks().empty()) selectedBoss2TaskId.clear();
    showSelectedBoss2Task();
}

void FIWorkspaceComponent::refresh()
{
    if (boss2DashboardVisible) { refreshBoss2Dashboard(); return; }
    const auto& track = fi.getTrack(selectedTrack);
    if (!track.active)
    {
        selectedTrack = -1;
        for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
            if (fi.getTrack(i).active) { selectedTrack = i; break; }
        if (selectedTrack < 0) selectedTrack = 0;
    }
    const auto& selected = fi.getTrack(selectedTrack);
    selectedParameters = realtime.getParameters(selectedTrack);
    realtime.setTrack(selectedTrack, selectedParameters, selected.active, selected.muted, selected.solo, selected.volume, selected.pan);
    sectionChoice.setSelectedId(realtime.getActiveSection()+1,juce::dontSendNotification);
    sectionBars.setValue(realtime.getSectionBars(realtime.getActiveSection()),juce::dontSendNotification);
    tempo.setValue(selectedParameters.tempoBpm, juce::dontSendNotification);
    rootNote.setValue(selectedParameters.rootNote,juce::dontSendNotification);
    velocity.setValue(selectedParameters.velocity,juce::dontSendNotification);
    gate.setValue(selectedParameters.gate,juce::dontSendNotification);
    divisionChoice.setSelectedId(selectedParameters.stepDivision,juce::dontSendNotification);
    volume.setValue(selected.volume, juce::dontSendNotification);
    pan.setValue(selected.pan, juce::dontSendNotification);
    scaleChoice.setSelectedId(selectedParameters.scale + 1, juce::dontSendNotification);
    generatorEnabled.setToggleState(selectedParameters.enabled, juce::dontSendNotification);
    for (int i = 0; i < 16; ++i)
        stepButtons[(size_t)i].setToggleState((selectedParameters.stepMask & (1u << i)) != 0, juce::dontSendNotification);
    trackChoice.clear(juce::dontSendNotification);
    for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
    {
        const auto& item = fi.getTrack(i);
        if (item.active)
            trackChoice.addItem(item.name + "  •  CH " + juce::String(item.midiChannel), i + 1);
    }
    trackChoice.setSelectedId(selectedTrack + 1, juce::dontSendNotification);
    mute.setButtonText(selected.muted ? "UNMUTE" : "MUTE");
    solo.setButtonText(selected.solo ? "UNSOLO" : "SOLO");
    lock.setButtonText(selected.locked ? "UNLOCK" : "LOCK");
    duplicate.setEnabled(selected.active && fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    addTrack.setEnabled(fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    undo.setEnabled(fi.historyDepth(selectedTrack) > 0 && !selected.locked);
    approveApply.setEnabled(!fi.pendingRequests().empty());
    const auto& selectedPadData = fi.getPercussionPad(selectedPad);
    const juce::String padGroup = selectedPad < 10 ? "LOW" : (selectedPad < 20 ? "MID" : (selectedPad < 30 ? "HIGH" : "FX"));
    padSelectionStatus.setText("PAD " + juce::String(selectedPad + 1) + "  /  " + padGroup
        + "  /  " + (selectedPadData.enabled ? "ON" : "OFF"), juce::dontSendNotification);
    padLayerChoice.setSelectedId(static_cast<int>(selectedPadData.layer) + 1, juce::dontSendNotification);
    padVelocity.setValue(selectedPadData.velocity, juce::dontSendNotification);
    padLayerChoice.setEnabled(!selectedPadData.locked);
    padVelocity.setEnabled(!selectedPadData.locked);
    padLockToggle.setButtonText(selectedPadData.locked ? "UNLOCK PAD" : "LOCK PAD");
    for (int step = 0; step < 16; ++step)
    {
        const bool active = (selectedPadData.stepMask & static_cast<std::uint16_t>(1u << step)) != 0;
        auto& button = padStepButtons[static_cast<size_t>(step)];
        button.setEnabled(!selectedPadData.locked);
        button.setColour(juce::TextButton::buttonColourId,
            active ? Theme::sky.withAlpha(0.24f) : Theme::panelRaised);
        button.setColour(juce::TextButton::textColourOffId, active ? Theme::ice : Theme::muted);
    }
    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        const auto& pad = fi.getPercussionPad(i);
        realtime.setPad(i, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setToggleState(pad.enabled, juce::dontSendNotification);
        button.setEnabled(!pad.locked);
        button.setVisible(!pianoRollVisible);
        button.setColour(juce::TextButton::buttonColourId,
            pad.enabled ? Theme::sky.withAlpha(0.18f) : Theme::panelRaised);
    }
    pianoRoll->setVisible(pianoRollVisible);
    pianoRollToggle.setButtonText(pianoRollVisible ? "SHOW PADS" : "PIANO ROLL");
    pianoRoll->repaint();
    repaint();
}

void FIWorkspaceComponent::timerCallback()
{
    refresh();
}

void FIWorkspaceComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(Theme::panelRaised);
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.0f);
    auto header = getLocalBounds().reduced(12);
    g.setColour(Theme::sky);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    g.drawText(boss2DashboardVisible ? "BOSS-2  /  INTELLIGENT CORE TASK CONTROL" : "FI OFFICE  /  TRACK EXECUTION & PERCUSSION", header.removeFromTop(24), juce::Justification::centredLeft);
    g.setColour(Theme::muted);
    g.setFont(11.0f);
    g.drawText(boss2DashboardVisible
        ? "WORK ORDERS  •  REPORT REVIEW  •  APPROVAL GATE  •  TASK LIFECYCLE"
        : "MAX 20 SLOTS (COMPOSITION + OPTIONAL EXTERNAL MIDI)  •  40 PERCUSSION PADS OUTSIDE SLOT COUNT",
        header.removeFromTop(20), juce::Justification::centredLeft);
}

void FIWorkspaceComponent::resized()
{
    auto area = getLocalBounds().reduced(14);
    area.removeFromTop(48);
    auto dashboardHeader = area.removeFromTop(28);
    boss2DashboardToggle.setBounds(dashboardHeader.removeFromLeft(190).reduced(1));
    area.removeFromTop(4);
    if (boss2DashboardVisible)
    {
        auto createRow = area.removeFromTop(30);
        taskAssigneeChoice.setBounds(createRow.removeFromLeft(150).reduced(1));
        taskPriorityChoice.setBounds(createRow.removeFromLeft(100).reduced(1));
        taskTitleEditor.setBounds(createRow.removeFromLeft(juce::jmax(160, createRow.getWidth() - 112)).reduced(1));
        createOfficeTask.setBounds(createRow.removeFromRight(108).reduced(1));
        area.removeFromTop(4);
        taskInstructionsEditor.setBounds(area.removeFromTop(64).reduced(1));
        area.removeFromTop(4);
        auto selectionRow = area.removeFromTop(30);
        boss2TaskChoice.setBounds(selectionRow.removeFromLeft(juce::jmax(220, selectionRow.getWidth() - 112)).reduced(1));
        refreshOfficeTasks.setBounds(selectionRow.removeFromRight(108).reduced(1));
        area.removeFromTop(4);
        taskReportViewer.setBounds(area.removeFromTop(juce::jmin(190, juce::jmax(120, area.getHeight() / 2))).reduced(1));
        area.removeFromTop(4);
        taskReviewNoteEditor.setBounds(area.removeFromTop(54).reduced(1));
        area.removeFromTop(4);
        auto actions = area.removeFromTop(32);
        juce::Component* buttons[] = { &approveOfficeTask, &reviseOfficeTask, &retryOfficeTask,
            &cancelOfficeTask, &requestOfficeTaskStatus, &applyApprovedOfficeTask };
        const int widths[] = { 82, 132, 72, 82, 130, 112 };
        for (size_t i = 0; i < 6; ++i)
        {
            buttons[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(1));
            actions.removeFromLeft(3);
        }
        area.removeFromTop(3);
        officeDashboardStatus.setBounds(area.removeFromTop(24));
        return;
    }
    auto row = area.removeFromTop(34);
    trackChoice.setBounds(row.removeFromLeft(220)); row.removeFromLeft(8);
    referenceChoice.setBounds(row.removeFromLeft(190)); row.removeFromLeft(8);
    addTrack.setBounds(row.removeFromLeft(100)); row.removeFromLeft(5);
    duplicate.setBounds(row.removeFromLeft(100));
    area.removeFromTop(6);
    auto actions = area.removeFromTop(34);
    juce::Component* controls[] = { &recreate, &regenerate, &approveApply, &mute, &solo, &lock, &undo };
    const int widths[] = { 104, 112, 124, 76, 76, 76, 76 };
    for (size_t i=0;i<7;++i) { controls[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(2)); actions.removeFromLeft(4); }
    area.removeFromTop(5);
    auto sectionRow = area.removeFromTop(28);
    sectionChoice.setBounds(sectionRow.removeFromLeft(180)); sectionRow.removeFromLeft(8);
    sectionBars.setBounds(sectionRow.removeFromLeft(180));
    area.removeFromTop(4);
    auto generatorRow = area.removeFromTop(28);
    tempo.setBounds(generatorRow.removeFromLeft(170)); generatorRow.removeFromLeft(5);
    scaleChoice.setBounds(generatorRow.removeFromLeft(132)); generatorRow.removeFromLeft(5);
    generatorEnabled.setBounds(generatorRow.removeFromLeft(118)); generatorRow.removeFromLeft(5);
    volume.setBounds(generatorRow.removeFromLeft(112)); generatorRow.removeFromLeft(4);
    pan.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    rootNote.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    velocity.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    gate.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    divisionChoice.setBounds(generatorRow.removeFromLeft(80));
    area.removeFromTop(3);
    auto steps = area.removeFromTop(26);
    const int stepWidth = juce::jmax(20, (steps.getWidth() - 30) / 16);
    for (int i = 0; i < 16; ++i) { stepButtons[(size_t)i].setBounds(steps.removeFromLeft(stepWidth).reduced(1)); steps.removeFromLeft(1); }
    area.removeFromTop(3);
    auto padEditRow = area.removeFromTop(28);
    padSelectionStatus.setBounds(padEditRow.removeFromLeft(150));
    padLayerChoice.setBounds(padEditRow.removeFromLeft(92).reduced(1));
    padVelocity.setBounds(padEditRow.removeFromLeft(180).reduced(1));
    padLockToggle.setBounds(padEditRow.removeFromLeft(100).reduced(1));
    area.removeFromTop(2);
    auto padSteps = area.removeFromTop(22);
    const int padStepWidth = juce::jmax(16, (padSteps.getWidth() - 30) / 16);
    for (int step = 0; step < 16; ++step)
    {
        padStepButtons[static_cast<size_t>(step)].setBounds(padSteps.removeFromLeft(padStepWidth).reduced(1));
        padSteps.removeFromLeft(1);
    }
    auto statusRow = area.removeFromTop(26);
    status.setBounds(statusRow.removeFromLeft(juce::jmax(140,statusRow.getWidth()-354)));
    exportAllMidi.setBounds(statusRow.removeFromRight(108).reduced(2));
    exportMidi.setBounds(statusRow.removeFromRight(112).reduced(2));
    pianoRollToggle.setBounds(statusRow.removeFromRight(126).reduced(2));
    area.removeFromTop(4);
    pianoRoll->setBounds(area);
    pianoRoll->setVisible(pianoRollVisible);
    const int gap = 5;
    const int cellW = (area.getWidth() - gap * 9) / 10;
    const int cellH = juce::jmax(26, (area.getHeight() - gap * 3) / 4);
    for (int i=0;i<FITrackOffice::percussionPadCount;++i)
    {
        const int r=i/10, c=i%10;
        padButtons[static_cast<size_t>(i)].setVisible(!pianoRollVisible);
        padButtons[static_cast<size_t>(i)].setBounds(area.getX()+c*(cellW+gap),
            area.getY()+r*(cellH+gap),cellW,cellH);
    }
}
}
