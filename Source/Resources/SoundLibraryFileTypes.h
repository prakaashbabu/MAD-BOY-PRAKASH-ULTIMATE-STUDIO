#pragma once

#include <JuceHeader.h>

namespace mbp::resources
{
enum class SoundLibraryCategory
{
    all = 0,
    audioSamples,
    midi,
    presets
};

inline bool isAudioSampleExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".wav" || extension == ".aif" || extension == ".aiff"
        || extension == ".flac" || extension == ".mp3" || extension == ".ogg";
}

inline bool isMidiExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".mid" || extension == ".midi";
}

inline bool isPresetExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".sf2" || extension == ".sfz" || extension == ".fst"
        || extension == ".fxp" || extension == ".fxb" || extension == ".nki"
        || extension == ".nksf";
}

inline bool isCataloguedLibraryExtension(juce::String extension)
{
    return isAudioSampleExtension(extension) || isMidiExtension(extension)
        || isPresetExtension(extension);
}

inline bool matchesLibraryCategory(juce::String extension, int category)
{
    switch (static_cast<SoundLibraryCategory>(category))
    {
        case SoundLibraryCategory::all: return isCataloguedLibraryExtension(extension);
        case SoundLibraryCategory::audioSamples: return isAudioSampleExtension(extension);
        case SoundLibraryCategory::midi: return isMidiExtension(extension);
        case SoundLibraryCategory::presets: return isPresetExtension(extension);
        default: return false;
    }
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
