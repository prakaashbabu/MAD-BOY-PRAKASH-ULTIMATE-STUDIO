#pragma once
#include "Boss1ComposerEngine.h"
namespace mbp::office {
class Boss1MidiComposer {
public:
 struct Options { int bars=8, beatsPerBar=4, ticksPerQuarter=480, rootMidiNote=60, velocity=92; bool minor=false; };
 static bool exportMidi(const CompositionBrief&, const juce::File&, const Options&, juce::String* error=nullptr);
};
}