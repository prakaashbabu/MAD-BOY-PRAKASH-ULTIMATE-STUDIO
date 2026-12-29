#pragma once
#include "Boss3ResearchEngine.h"

namespace mbp::office
{
// Uses locally installed Poppler/Tesseract and whisper.cpp executables.
// No network calls are made; executable/model paths are supplied through environment variables.
class OfflineEvidenceExtractionProvider final : public EvidenceExtractionProvider
{
public:
    explicit OfflineEvidenceExtractionProvider(const juce::String& whisperModelOverride = {});

    bool isPdfExtractionConfigured() const noexcept;
    bool isAudioTranscriptionConfigured() const noexcept;

    bool extractPdfText(const juce::File& source, juce::String& text,
                        juce::String& provider) override;
    bool transcribeAudio(const juce::File& source, juce::String& transcript,
                         juce::String& language, juce::String& provider) override;

private:
    juce::String pdfToTextExecutable;
    juce::String pdfToImageExecutable;
    juce::String tesseractExecutable;
    juce::String tesseractLanguages;
    juce::String whisperExecutable;
    juce::String whisperModel;
};
}
