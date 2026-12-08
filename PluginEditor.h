#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "../UI/Theme.h"

class MadBoyPrakashAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit MadBoyPrakashAudioProcessorEditor(MadBoyPrakashAudioProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    MadBoyPrakashAudioProcessor& processor;
    juce::Label title;
    juce::Label subtitle;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MadBoyPrakashAudioProcessorEditor)
};
