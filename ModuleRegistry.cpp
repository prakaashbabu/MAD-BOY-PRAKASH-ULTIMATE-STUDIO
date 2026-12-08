#include "ModuleRegistry.h"
#include "Logger.h"

namespace mbp
{
bool ModuleRegistry::registerModule(std::unique_ptr<IModule> module)
{
    if (module == nullptr || module->getId().isEmpty() || findById(module->getId()) != nullptr)
        return false;
    modules.push_back(std::move(module));
    return true;
}
void ModuleRegistry::initialiseAll()
{
    for (auto& module : modules)
        if (!module->initialise()) Logger::warning("Module initialisation failed: " + module->getId());
}
void ModuleRegistry::prepareAll() { for (auto& module : modules) module->prepare(); }
void ModuleRegistry::releaseAll() { for (auto& module : modules) module->release(); }
void ModuleRegistry::processAll(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    for (auto& module : modules) module->process(audio, midi);
}
IModule* ModuleRegistry::findById(const juce::String& id) const noexcept
{
    for (const auto& module : modules) if (module->getId() == id) return module.get();
    return nullptr;
}
}
