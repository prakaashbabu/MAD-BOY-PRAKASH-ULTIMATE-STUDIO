#include "PluginEditor.h"

MadBoyPrakashAudioProcessorEditor::MadBoyPrakashAudioProcessorEditor(MadBoyPrakashAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setSize(920, 620);
    title.setText("MAD BOY PRAKASH", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(30.0f, juce::Font::bold)));
    title.setColour(juce::Label::textColourId, mbp::Theme::gold);
    title.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(title);
    subtitle.setText("ULTIMATE STUDIO  •  FOUNDATION BUILD", juce::dontSendNotification);
    subtitle.setFont(juce::Font(juce::FontOptions(14.0f)));
    subtitle.setColour(juce::Label::textColourId, juce::Colours::silver);
    subtitle.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(subtitle);
}

void MadBoyPrakashAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(mbp::Theme::background);
    g.setColour(mbp::Theme::panel);
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(18.0f), 14.0f);
    g.setColour(mbp::Theme::gold.withAlpha(0.7f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(18.0f), 14.0f, 1.5f);
    g.setColour(juce::Colours::white.withAlpha(0.7f));
    g.setFont(15.0f);
    g.drawFittedText("Core architecture is online. Production modules are introduced in the next stages.",
                     getLocalBounds().reduced(60, 150), juce::Justification::centred, 3);
}

void MadBoyPrakashAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(40);
    title.setBounds(area.removeFromTop(90));
    subtitle.setBounds(area.removeFromTop(35));
    juce::ignoreUnused(processor);
}
