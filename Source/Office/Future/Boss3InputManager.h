#pragma once
#include <JuceHeader.h>
namespace mbp::office {
enum class Boss3InputKind { Audio, Midi, Pdf, Document, Image, Text, Unknown };
struct Boss3InputSegment { juce::File file; juce::int64 sourceOffset = 0; juce::int64 byteCount = 0; juce::String sha256; };
struct Boss3InputDescriptor {
 juce::String inputId, sourceName, sourcePath, sha256, extension;
 Boss3InputKind kind = Boss3InputKind::Unknown;
 juce::int64 byteSize = 0;
 juce::Array<Boss3InputSegment> segments;
 juce::File manifestFile;
};
/** BOSS-3 bounded streaming intake. Staging is not extraction or musical interpretation. */
class Boss3InputManager {
public:
 static constexpr juce::int64 maximumInputBytes = 400LL * 1024LL * 1024LL;
 static constexpr juce::int64 segmentBytes = 8LL * 1024LL * 1024LL;
 static constexpr juce::int64 overlapBytes = 1LL * 1024LL * 1024LL;
 explicit Boss3InputManager(juce::File stagingRoot);
 void setStagingRoot(juce::File stagingRoot);
 bool initialise(juce::String& error);
 bool stage(const juce::File& source, Boss3InputDescriptor& descriptor, juce::String& error);
 bool loadStagedDescriptor(const juce::String& inputId, Boss3InputDescriptor& descriptor, juce::String& error) const;
 bool reassembleStagedInput(const juce::String& inputId, juce::File& outputFile, juce::String& error) const;
 juce::String inspectStagingRecovery() const;
 static Boss3InputKind classifyExtension(const juce::String& extension) noexcept;
 static juce::String kindName(Boss3InputKind kind);
private: juce::File root;
};
}
