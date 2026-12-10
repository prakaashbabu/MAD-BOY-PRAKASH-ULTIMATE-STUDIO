#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ResearchEngine.h"

class Boss3ToolchainTests final : public juce::UnitTest
{
public:
    Boss3ToolchainTests() : UnitTest("BOSS-3 Local Research Toolchain Discovery", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("Toolchain report identifies each optional local dependency");
        const auto status = Boss3ResearchEngine::detectLocalToolchain();
        const auto report = status.summary();
        expect(report.contains("Poppler pdftotext"));
        expect(report.contains("Tesseract OCR"));
        expect(report.contains("whisper.cpp CLI"));
        expect(report.contains("Pandoc document converter"));
        // Availability is machine-specific; absence must be reported, not treated as a test failure.

        beginTest("Pandoc alone qualifies as a document extraction tool");
        ResearchToolchainStatus pandocOnly;
        pandocOnly.pandocDocument = true;
        expect(pandocOnly.hasDocumentExtraction());
        ResearchToolchainStatus noDocumentTools;
        noDocumentTools.whisperCpp = true;
        expect(!noDocumentTools.hasDocumentExtraction());

        beginTest("MIDI analysis emits descriptive profiles without claiming musical identity");
        juce::File temp = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-BOSS3-MIDI-Test");
        temp.deleteRecursively();
        const auto tempCreated = temp.createDirectory();
        expect(tempCreated.wasOk() || temp.isDirectory());
        const auto midiPath = temp.getChildFile("profile.mid");
        juce::MidiFile midi;
        midi.setTicksPerQuarterNote(960);
        juce::MidiMessageSequence sequence;
        sequence.addEvent(juce::MidiMessage::tempoMetaEvent(500000), 0.0);
        sequence.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0.0);
        sequence.addEvent(juce::MidiMessage::noteOff(1, 60), 480.0);
        sequence.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8) 90), 960.0);
        sequence.addEvent(juce::MidiMessage::noteOff(1, 64), 1440.0);
        sequence.updateMatchedPairs();
        midi.addTrack(sequence);
        {
            juce::FileOutputStream output(midiPath);
            expect(output.openedOk());
            if (output.openedOk()) { expect(midi.writeTo(output)); output.flush(); }
        }
        juce::String midiReport;
        expect(Boss3ResearchEngine::analyseMidiFile(midiPath, midiReport));
        expect(midiReport.contains("C:1"));
        expect(midiReport.contains("E:1"));
        expect(midiReport.contains("16-step onset-position counts"));
        expect(midiReport.contains("do not identify raga, scale, tala"));
        temp.deleteRecursively();

        beginTest("Research protocol does not claim evidence before a source is attached");
        const auto finding = Boss3ResearchEngine::prepareResearch("Analyse an Odia folk lecture recording.");
        expect(finding.methodology.contains("testable claims"));
        expect(finding.limitation.contains("No claim becomes VERIFIED"));
    }
};

static Boss3ToolchainTests boss3ToolchainTests;
