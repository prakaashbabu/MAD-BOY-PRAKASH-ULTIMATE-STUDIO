#include "PluginState.h"
#include "ConfigService.h"
namespace mbp
{
void PluginState::saveTo(juce::MemoryBlock& destination, const ConfigService& config) const
{
    auto xml = config.toValueTree().createXml();
    if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary(*xml, destination);
}
bool PluginState::loadFrom(const void* data, int size, ConfigService& config) const
{
    std::unique_ptr<juce::XmlElement> xml(juce::AudioProcessor::getXmlFromBinary(data, size));
    if (xml == nullptr) return false;
    config.fromValueTree(juce::ValueTree::fromXml(*xml));
    return true;
}
}
