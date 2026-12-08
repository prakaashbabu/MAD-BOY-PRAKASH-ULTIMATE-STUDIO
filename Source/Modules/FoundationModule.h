#pragma once
#include "../Core/IModule.h"
namespace mbp
{
class FoundationModule final : public IModule
{
public:
    juce::String getId() const override { return "foundation"; }
    juce::String getDisplayName() const override { return "Foundation"; }
    bool initialise() override { ready = true; return true; }
    void prepare() override {}
    void release() override { ready = false; }
    void process(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
private:
    bool ready = false;
};
}
