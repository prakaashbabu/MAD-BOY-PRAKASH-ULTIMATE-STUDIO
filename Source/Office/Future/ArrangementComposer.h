#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office
{
class ArrangementComposer
{
public:
    enum class Style { OdiaSambalpuriFolk, IndianClassical, Rock, Electronic, General };
    enum class Role { Melody, Bass, Chords, Rhythm };

    struct Settings
    {
        Style style = Style::General;
        int bpm = 105;
        int rootNote = 60;
        int meterNumerator = 4;
        int meterDenominator = 4;
        int barsPerSection = 4;
        int sectionCount = 8;
        int velocity = 96;
        bool minor = false; // Legacy explicit natural-minor switch; false does not imply major.
        juce::Array<int> scalePitchClasses; // Explicit pitch classes (0-11); empty means unspecified.
    };
    struct Note
    {
        int pitch = 60;
        int velocity = 96;
        double startBeat = 0.0;
        double lengthBeats = 1.0;
    };
    struct Track
    {
        Role role = Role::Melody;
        juce::String name;
        int midiChannel = 1;
        std::vector<Note> notes;
    };
    struct Section
    {
        juce::String name;
        double startBeat = 0.0;
        double lengthBeats = 0.0;
    };
    struct Arrangement
    {
        Settings settings;
        std::vector<Track> tracks;
        std::vector<Section> sections;
        bool valid = false;
        juce::String validationMessage;
    };

    // Produces an editable, deterministic multi-role MIDI proposal. It never writes to FI.
    static Arrangement compose(const Settings& settings);
    static bool validate(const Arrangement& arrangement, juce::String* reason = nullptr);
    static juce::String styleName(Style style);
};
}
