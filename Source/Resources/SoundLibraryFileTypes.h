#pragma once

#include <JuceHeader.h>

namespace mbp::resources
{
inline bool isAudioSampleExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".wav" || extension == ".aif" || extension == ".aiff"
        || extension == ".flac" || extension == ".mp3" || extension == ".ogg";
}

inline bool isCataloguedLibraryExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return isAudioSampleExtension(extension)
        || extension == ".mid" || extension == ".midi" || extension == ".sf2"
        || extension == ".sfz" || extension == ".fst" || extension == ".fxp"
        || extension == ".fxb" || extension == ".nki" || extension == ".nksf";
}

inline bool isAudioSampleFile(const juce::File& file)
{
    return isAudioSampleExtension(file.getFileExtension());
}

inline bool isCataloguedLibraryFile(const juce::File& file)
{
    return isCataloguedLibraryExtension(file.getFileExtension());
}
} // namespace mbp::resources
