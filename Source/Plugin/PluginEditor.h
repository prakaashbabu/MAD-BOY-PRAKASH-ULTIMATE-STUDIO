#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "../UI/Theme.h"

class MadBoyPrakashAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MadBoyPrakashAudioProcessorEditor(MadBoyPrakashAudioProcessor&);
    ~MadBoyPrakashAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class StudioLookAndFeel;
    class StudioPage;
    void showPage(int pageIndex);
    void updateNavigation();
    void timerCallback() override;

    MadBoyPrakashAudioProcessor& processor;
    std::unique_ptr<StudioLookAndFeel> studioLookAndFeel;
    juce::Label brand;
    juce::Label product;
    juce::Label status;
    juce::Label pageTitle;
    juce::Label pageDescription;
    juce::TextButton homeButton { "OVERVIEW" };
    juce::TextButton compositionButton { "COMPOSITION" };
    juce::TextButton rhythmButton { "RHYTHM" };
    juce::TextButton instrumentsButton { "INSTRUMENTS" };
    juce::TextButton midiButton { "MIDI TOOLS" };
    juce::TextButton libraryButton { "LIBRARY" };
    juce::TextButton bossOfficeButton { "BOSS OFFICE" };
    juce::TextButton fiButton { "FI OFFICE" };
    juce::TextButton settingsButton { "SETTINGS" };
    std::array<juce::TextButton*, 9> navigation {};
    std::unique_ptr<StudioPage> page;
    int currentPage = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MadBoyPrakashAudioProcessorEditor)
};
