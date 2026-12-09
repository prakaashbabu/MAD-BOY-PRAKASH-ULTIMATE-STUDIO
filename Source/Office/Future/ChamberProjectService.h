#pragma once
#include <JuceHeader.h>
namespace mbp::office {
class ChamberProjectService {
public:
 explicit ChamberProjectService(juce::File root);
 bool isReady() const noexcept;
 juce::String list(const juce::String& folder={}) const;
 juce::String read(const juce::String& path) const;
 bool create(const juce::String& path,const juce::String& contents,juce::String* error=nullptr) const;
private:
 bool resolve(const juce::String&,juce::File&) const;
 static bool allowed(const juce::String&);
 juce::File permittedRoot;
};
}