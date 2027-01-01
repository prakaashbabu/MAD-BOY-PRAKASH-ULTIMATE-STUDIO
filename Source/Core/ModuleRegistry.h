#pragma once
#include <JuceHeader.h>
#include "IModule.h"
#include <memory>
#include <vector>

namespace mbp
{
class ModuleRegistry
{
public:
    bool registerModule(std::unique_ptr<IModule> module);
    void initialiseAll();
    void prepareAll();
    void releaseAll();
    void processAll(juce::AudioBuffer<float>&, juce::MidiBuffer&);
    int size() const noexcept { return static_cast<int>(modules.size()); }
    IModule* findById(const juce::String& id) const noexcept;
private:
    std::vector<std::unique_ptr<IModule>> modules;
};
}
