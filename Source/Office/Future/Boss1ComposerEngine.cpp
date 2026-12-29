#include "Boss1ComposerEngine.h"
#include "ArrangementComposer.h"
#include <algorithm>
#include "MusicVidyaKnowledgeBase.h"
#include "OfficeAdvancedServices.h"
#include <cmath>

namespace mbp::office
{
namespace
{
bool mentions(const juce::String& text, const juce::String& term)
{
    return text.containsIgnoreCase(term);
}

juce::String valueAfter(const juce::String& text, const juce::String& marker)
{
    const auto position = text.indexOfIgnoreCase(marker);
    if (position < 0)
        return {};
    auto value = text.substring(position + marker.length()).trimStart();
    if (value.startsWithChar(':') || value.startsWithChar('='))
        value = value.substring(1).trimStart();
    const auto end = value.indexOfAnyOf(";,\n\r");
    if (end >= 0)
        value = value.substring(0, end);
    return value.trim();
}

juce::String numericBefore(const juce::String& text, const juce::String& marker)
{
    const auto position = text.indexOfIgnoreCase(marker);
    if (position <= 0)
        return {};
    auto prefix = text.substring(0, position).trimEnd();
    const auto space = prefix.lastIndexOfChar(' ');
    const auto token = prefix.substring(space + 1).trim();

    // Do not treat words such as "at" in "song at BPM 115" as a
    // numeric value. Returning an empty token lets the caller parse after BPM.
    if (token.isEmpty() || !token.containsOnly("0123456789."))
        return {};
    return token;
}

void addRole(juce::StringArray& roles, const juce::String& instrument,
             const juce::String& role)
{
    if (roles.contains(instrument))
        return;
    roles.add(instrument + " — " + role);
}

void buildRegionalRoles(const juce::String& text, juce::StringArray& roles)
{
    if (mentions(text, "dhol")) addRole(roles, "Dhol", "primary pulse and section accents");
    if (mentions(text, "madal")) addRole(roles, "Madal", "subdivision and rolling rhythmic response");
    if (mentions(text, "nishan")) addRole(roles, "Nishan", "low ceremonial emphasis; verify local tuning and pattern");
    if (mentions(text, "muhuri")) addRole(roles, "Muhuri", "melodic calls and phrase responses");
    if (mentions(text, "tasha")) addRole(roles, "Tasha", "high-energy rhythmic punctuation");
    if (mentions(text, "ghumura")) addRole(roles, "Ghumura", "rhythmic motif; confirm the selected regional variant");
    if (mentions(text, "flute") || mentions(text, "bansi"))
        addRole(roles, "Flute/Bansi", "secondary melodic response and breath-shaped fills");
    if (mentions(text, "harmonium"))
        addRole(roles, "Harmonium", "tonal support; keep voicing subordinate to the lead");
    if (mentions(text, "bass"))
        addRole(roles, "Bass", "root movement and low-frequency rhythmic support");
    if (mentions(text, "strings") || mentions(text, "violin"))
        addRole(roles, "Strings", "sustained harmonic colour and transitions");
}

juce::String listOrUnspecified(const juce::StringArray& values)
{
    return values.isEmpty() ? "Not specified; leave the part unassigned." : values.joinIntoString("\n  - ");
}
}

Boss1ComposerEngine::Boss1ComposerEngine(OfficeCore& office,
                                         const MusicVidyaKnowledgeBase* knowledge) noexcept
    : OfficeWorker(office, MemberId::Boss1Composer), knowledgeBase(knowledge) {}

bool Boss1ComposerEngine::parseMeter(const juce::String& raw, int& numerator,
                                     int& denominator, bool& specified)
{
    numerator = 0;
    denominator = 0;
    specified = false;
    const auto text = raw.trim();
    if (text.isEmpty())
        return true;
    const int slash = text.indexOfChar('/');
    if (slash <= 0 || slash != text.lastIndexOfChar('/') || slash == text.length() - 1)
        return false;
    const auto top = text.substring(0, slash).trim();
    const auto bottom = text.substring(slash + 1).trim();
    if (top.isEmpty() || bottom.isEmpty()
        || !top.containsOnly("0123456789") || !bottom.containsOnly("0123456789"))
        return false;
    const int n = top.getIntValue();
    const int d = bottom.getIntValue();
    if (n < 1 || n > 16 || (d != 2 && d != 4 && d != 8 && d != 16))
        return false;
    numerator = n;
    denominator = d;
    specified = true;
    return true;
}

CompositionBrief Boss1ComposerEngine::analyseBrief(const juce::String& instructions)
{
    CompositionBrief brief;
    const auto text = instructions.trim();
    brief.objective = text;
    brief.style = "Custom / unclassified; request clarification or use a neutral draft.";
    brief.constraints =
        "Preserve every explicit user constraint. Missing key, scale, tala, meter, language or "
        "instrument details remain unspecified; do not silently invent them.";
    brief.deliverable =
        "A structured composition brief with section plan, instrument-role map, groove direction, "
        "vocal phrasing notes and independently editable MIDI-part requirements.";

    // Keep the regional-variant review requirement in the constraints as well as
    // the style label, so downstream planning and validation cannot overlook it.
    if (mentions(text, "sambalpuri") || mentions(text, "kosli"))
        brief.constraints = "Identify the requested regional variant before applying tradition-specific rules. "
            + brief.constraints;

    if (mentions(text, "sambalpuri") || mentions(text, "kosli"))
        brief.style = "Sambalpuri/Kosli folk request; regional variant must be identified before tradition-specific claims are treated as rules.";
    else if (mentions(text, "odia") || mentions(text, "odissi"))
        brief.style = "Odia music request; distinguish Odissi classical, devotional and regional folk contexts.";
    else if (mentions(text, "classical") || mentions(text, "raga") || mentions(text, "raag"))
        brief.style = "Indian classical request; raga grammar, pakad, chalan, tala and laya require explicit identification.";
    else if (mentions(text, "bhajan") || mentions(text, "devotional"))
        brief.style = "Devotional request; preserve the requested language, lyrical prosody and congregational phrasing.";
    else if (mentions(text, "rock") || mentions(text, "metal"))
        brief.style = "Band-oriented request; define guitar, bass, drum and vocal roles.";
    else if (mentions(text, "electronic") || mentions(text, "edm"))
        brief.style = "Electronic request; define pulse, sound palette, bass design and transitions.";

    if (mentions(text, "odia")) brief.language = "Odia";
    else if (mentions(text, "sambalpuri") || mentions(text, "kosli")) brief.language = "Sambalpuri";
    else if (mentions(text, "hindi")) brief.language = "Hindi";

    auto bpmText = numericBefore(text, "bpm");
    if (bpmText.isEmpty())
        bpmText = valueAfter(text, "bpm");
    if (bpmText.isEmpty())
        bpmText = valueAfter(text, "tempo");

    // Parse the first numeric token explicitly. This also handles the natural
    // phrasing "at BPM 115" without treating the word "at" as the tempo.
    if (bpmText.isNotEmpty())
    {
        const auto token = bpmText.trim().upToFirstOccurrenceOf(" ", false, false)
                                      .upToFirstOccurrenceOf(",", false, false);
        const auto bpm = token.getDoubleValue();
        if (std::isfinite(bpm) && bpm >= 30.0 && bpm <= 300.0)
        {
            brief.tempoBpm = bpm;
            brief.tempoWasSpecified = true;
        }
    }

    const auto slash = text.indexOfChar('/');
    if (slash > 0 && slash < text.length() - 1)
    {
        int meterStart = slash;
        while (meterStart > 0 && text[meterStart - 1] >= '0' && text[meterStart - 1] <= '9')
            --meterStart;
        int meterEnd = slash + 1;
        while (meterEnd < text.length() && text[meterEnd] >= '0' && text[meterEnd] <= '9')
            ++meterEnd;
        parseMeter(text.substring(meterStart, meterEnd), brief.meterNumerator,
                   brief.meterDenominator, brief.meterWasSpecified);
    }

    brief.requestedKey = valueAfter(text, "key");
    brief.requestedScale = valueAfter(text, "scale");
    if (brief.requestedKey.isNotEmpty())
        brief.constraints = "Requested key: " + brief.requestedKey + ". " + brief.constraints;
    if (brief.requestedScale.isNotEmpty())
        brief.constraints = "Requested scale: " + brief.requestedScale + ". " + brief.constraints;

    if (mentions(text, "intro")) brief.sectionPlan.add("Intro — establish tonal centre and groove without crowding the lead.");
    else brief.sectionPlan.add("Intro — establish the tonal centre and introduce the rhythmic identity.");
    brief.sectionPlan.add("Main theme / hook — present a short, memorable motif.");
    if (mentions(text, "verse") || mentions(text, "antara") || mentions(text, "lyrics"))
        brief.sectionPlan.add("Verse / antara — fit melodic stresses to the supplied lyric prosody; leave singer breathing space.");
    brief.sectionPlan.add("Interlude — use a distinct instrumental response; avoid duplicating the vocal hook.");
    brief.sectionPlan.add("Return / variation — restate the hook with controlled melodic or rhythmic variation.");
    brief.sectionPlan.add("Outro — resolve the phrase and release percussion deliberately.");

    buildRegionalRoles(text, brief.instrumentRoles);
    if (brief.instrumentRoles.isEmpty())
    {
        if (mentions(text, "folk"))
        {
            addRole(brief.instrumentRoles, "Lead instrument", "carry the main motif");
            addRole(brief.instrumentRoles, "Percussion", "establish the selected folk groove; instrument not yet specified");
            addRole(brief.instrumentRoles, "Bass / drone", "support the tonal centre without masking the lead");
        }
        else
        {
            addRole(brief.instrumentRoles, "Lead", "carry the main motif");
            addRole(brief.instrumentRoles, "Rhythm", "support the requested meter and energy");
            addRole(brief.instrumentRoles, "Bass / harmony", "support the tonal centre and section movement");
        }
    }

    if (brief.tempoWasSpecified)
        brief.constraints = "Tempo locked to user request: " + juce::String(brief.tempoBpm, 2) + " BPM. " + brief.constraints;
    if (brief.meterWasSpecified)
        brief.constraints = "Meter locked to user request: " + juce::String(brief.meterNumerator)
            + "/" + juce::String(brief.meterDenominator) + ". " + brief.constraints;
    if (mentions(text, "tala") || mentions(text, "jhaptal") || mentions(text, "dadra")
        || mentions(text, "keherwa") || mentions(text, "kaharwa"))
        brief.constraints = "Preserve the named tala cycle and verify its regional/performer-specific accent pattern. " + brief.constraints;
    if (mentions(text, "midi"))
        brief.constraints = "Keep instrument parts independently editable and assign separate MIDI channels. " + brief.constraints;
    return brief;
}


juce::String Boss1ComposerEngine::buildFiTrackMidiProposal(const juce::String& instructions)
{
    if (!instructions.startsWithIgnoreCase("FI TRACK REQUEST:"))
        return "BOSS-1 FI MIDI proposal rejected: request header is missing.";

    const auto trackIdText = valueAfter(instructions, "Track ID:");
    const int trackId = trackIdText.getIntValue();
    if (trackIdText.isEmpty() || trackId < 0 || trackId >= 20)
        return "BOSS-1 FI MIDI proposal rejected: invalid FI track ID.";

    const auto trackName = valueAfter(instructions, "Track:");
    if (trackName.isEmpty())
        return "BOSS-1 FI MIDI proposal rejected: track role/name is missing.";

    const auto brief = analyseBrief(instructions);
    ArrangementComposer::Settings settings;
    settings.bpm = brief.tempoWasSpecified ? juce::roundToInt(brief.tempoBpm) : 105;
    settings.meterNumerator = brief.meterWasSpecified ? brief.meterNumerator : 4;
    settings.meterDenominator = brief.meterWasSpecified ? brief.meterDenominator : 4;
    const auto rootText = valueAfter(instructions, "Root MIDI note:");
    const int requestedRoot = rootText.getIntValue();
    const auto key = brief.requestedKey.trim().toUpperCase();
    const auto keyLetter = key.substring(0, 1);
    int keySemitone = keyLetter == "C" ? 0 : keyLetter == "D" ? 2 : keyLetter == "E" ? 4
        : keyLetter == "F" ? 5 : keyLetter == "G" ? 7 : keyLetter == "A" ? 9
        : keyLetter == "B" ? 11 : -1;
    if (keySemitone >= 0 && key.length() > 1)
    {
        if (key[1] == '#') ++keySemitone;
        else if (key[1] == 'B') --keySemitone;
    }
    const int keyRoot = keySemitone >= 0 ? 60 + ((keySemitone % 12 + 12) % 12) : 60;
    settings.rootNote = juce::jlimit(24, 96, requestedRoot > 0 ? requestedRoot : keyRoot);
    const auto scaleName = brief.requestedScale.trim().toLowerCase();
    if (scaleName == "major" || scaleName == "ionian") settings.scalePitchClasses.addArray({ 0, 2, 4, 5, 7, 9, 11 });
    else if (scaleName == "minor" || scaleName == "natural minor" || scaleName == "aeolian") settings.scalePitchClasses.addArray({ 0, 2, 3, 5, 7, 8, 10 });
    else if (scaleName == "major pentatonic") settings.scalePitchClasses.addArray({ 0, 2, 4, 7, 9 });
    else if (scaleName == "minor pentatonic") settings.scalePitchClasses.addArray({ 0, 3, 5, 7, 10 });
    else if (scaleName == "blues") settings.scalePitchClasses.addArray({ 0, 3, 5, 6, 7, 10 });
    if (scaleName.isNotEmpty() && settings.scalePitchClasses.isEmpty())
        return "BOSS-1 FI MIDI proposal rejected: the named scale '" + brief.requestedScale
            + "' has no reviewed pitch map. No MIDI was generated; add a verified scale mapping first.";
    settings.minor = false;
    settings.barsPerSection = 4;
    settings.sectionCount = 8;
    settings.velocity = 96;

    if (mentions(instructions, "sambalpuri") || mentions(instructions, "odia folk"))
        settings.style = ArrangementComposer::Style::OdiaSambalpuriFolk;
    else if (mentions(instructions, "indian classical") || mentions(instructions, "raga"))
        settings.style = ArrangementComposer::Style::IndianClassical;
    else if (mentions(instructions, "electronic"))
        settings.style = ArrangementComposer::Style::Electronic;
    else if (mentions(instructions, "rock"))
        settings.style = ArrangementComposer::Style::Rock;
    else
        settings.style = ArrangementComposer::Style::General;

    const auto arrangement = ArrangementComposer::compose(settings);
    if (!arrangement.valid)
        return "BOSS-1 FI MIDI proposal rejected: " + arrangement.validationMessage;

    ArrangementComposer::Role requestedRole = ArrangementComposer::Role::Melody;
    if (mentions(trackName, "bass"))
        requestedRole = ArrangementComposer::Role::Bass;
    else if (mentions(trackName, "percussion") || mentions(trackName, "drum")
        || mentions(trackName, "dhol") || mentions(trackName, "madal")
        || mentions(trackName, "nishan") || mentions(trackName, "tasha"))
        requestedRole = ArrangementComposer::Role::Rhythm;
    else if (mentions(trackName, "chord") || mentions(trackName, "harmony")
        || mentions(trackName, "keys") || mentions(trackName, "piano")
        || mentions(trackName, "pad") || mentions(trackName, "strings"))
        requestedRole = ArrangementComposer::Role::Chords;

    const auto selected = std::find_if(arrangement.tracks.begin(), arrangement.tracks.end(),
        [requestedRole](const ArrangementComposer::Track& track) { return track.role == requestedRole; });
    if (selected == arrangement.tracks.end() || selected->notes.empty()
        || selected->notes.size() > 2048)
        return "BOSS-1 FI MIDI proposal rejected: generated role is empty or exceeds the FI note limit.";

    juce::String report;
    report << "BOSS-1 FI TRACK MIDI PROPOSAL V1\n"
           << "Track ID: " << trackId << "\n"
           << "Track: " << trackName << "\n"
           << "Generated role: " << selected->name << "\n"
           << "Style: " << ArrangementComposer::styleName(settings.style) << "\n"
           << "Tempo: " << settings.bpm << " BPM\n"
           << "Meter: " << settings.meterNumerator << "/" << settings.meterDenominator << "\n"
           << "Key: " << (brief.requestedKey.isNotEmpty() ? brief.requestedKey : "Not specified") << "\n"
           << "Scale: " << (brief.requestedScale.isNotEmpty() ? brief.requestedScale : "Not specified") << "\n"
           << "Scale policy: " << (settings.scalePitchClasses.isEmpty() ? "No scale imposed; preserve the requested tradition for later reviewed composition." : "Explicit scale constraint applied to the generated draft.") << "\n"
           << "Sections: " << settings.sectionCount << " × " << settings.barsPerSection << " bars\n"
           << "Note count: " << static_cast<int>(selected->notes.size()) << "\n"
           << "MIDI_NOTE_DATA_V1\n";
    for (const auto& note : selected->notes)
        report << note.pitch << "," << note.velocity << ","
               << juce::String(note.startBeat, 3) << ","
               << juce::String(note.lengthBeats, 3) << "\n";
    report << "MIDI_NOTE_DATA_END\n"
           << "Review boundary: deterministic editable draft; BOSS-2 approval is required before FI applies it. "
           << "Regional authenticity is not certified by this generated pattern.";
    return report;
}


juce::String Boss1ComposerEngine::buildArrangementProposal(const juce::String& instructions)
{
    if (!instructions.startsWithIgnoreCase("ARRANGEMENT REQUEST:"))
        return "BOSS-1 arrangement proposal rejected: request header is missing.";

    const auto brief = analyseBrief(instructions);
    ArrangementComposer::Settings settings;
    settings.bpm = brief.tempoWasSpecified ? juce::roundToInt(brief.tempoBpm) : 105;
    settings.meterNumerator = brief.meterWasSpecified ? brief.meterNumerator : 4;
    settings.meterDenominator = brief.meterWasSpecified ? brief.meterDenominator : 4;

    const auto rootText = valueAfter(instructions, "Root MIDI note:");
    const int requestedRoot = rootText.getIntValue();
    const auto key = brief.requestedKey.trim().toUpperCase();
    const auto keyLetter = key.substring(0, 1);
    int keySemitone = keyLetter == "C" ? 0 : keyLetter == "D" ? 2 : keyLetter == "E" ? 4
        : keyLetter == "F" ? 5 : keyLetter == "G" ? 7 : keyLetter == "A" ? 9
        : keyLetter == "B" ? 11 : -1;
    if (keySemitone >= 0 && key.length() > 1)
    {
        if (key[1] == '#') ++keySemitone;
        else if (key[1] == 'B') --keySemitone;
    }
    const int keyRoot = keySemitone >= 0 ? 60 + ((keySemitone % 12 + 12) % 12) : 60;
    settings.rootNote = juce::jlimit(24, 96, requestedRoot > 0 ? requestedRoot : keyRoot);

    const auto scaleName = brief.requestedScale.trim().toLowerCase();
    if (scaleName == "major" || scaleName == "ionian") settings.scalePitchClasses.addArray({ 0, 2, 4, 5, 7, 9, 11 });
    else if (scaleName == "minor" || scaleName == "natural minor" || scaleName == "aeolian") settings.scalePitchClasses.addArray({ 0, 2, 3, 5, 7, 8, 10 });
    else if (scaleName == "major pentatonic") settings.scalePitchClasses.addArray({ 0, 2, 4, 7, 9 });
    else if (scaleName == "minor pentatonic") settings.scalePitchClasses.addArray({ 0, 3, 5, 7, 10 });
    else if (scaleName == "blues") settings.scalePitchClasses.addArray({ 0, 3, 5, 6, 7, 10 });
    if (scaleName.isNotEmpty() && settings.scalePitchClasses.isEmpty())
        return "BOSS-1 arrangement proposal rejected: the named scale '" + brief.requestedScale
            + "' has no reviewed pitch map. No MIDI was generated; add a verified scale mapping first.";

    const auto barsText = valueAfter(instructions, "Bars per section:");
    if (barsText.isNotEmpty()) settings.barsPerSection = juce::jlimit(1, 32, barsText.getIntValue());
    const auto sectionsText = valueAfter(instructions, "Section count:");
    if (sectionsText.isNotEmpty()) settings.sectionCount = juce::jlimit(1, 8, sectionsText.getIntValue());

    if (mentions(instructions, "sambalpuri") || mentions(instructions, "odia folk"))
        settings.style = ArrangementComposer::Style::OdiaSambalpuriFolk;
    else if (mentions(instructions, "indian classical") || mentions(instructions, "raga") || mentions(instructions, "raag"))
        settings.style = ArrangementComposer::Style::IndianClassical;
    else if (mentions(instructions, "electronic") || mentions(instructions, "edm"))
        settings.style = ArrangementComposer::Style::Electronic;
    else if (mentions(instructions, "rock") || mentions(instructions, "metal"))
        settings.style = ArrangementComposer::Style::Rock;

    const auto arrangement = ArrangementComposer::compose(settings);
    if (!arrangement.valid)
        return "BOSS-1 arrangement proposal rejected: " + arrangement.validationMessage;

    juce::String report;
    report << "BOSS-1 MULTI-ROLE ARRANGEMENT PROPOSAL V1\n"
           << "Style: " << ArrangementComposer::styleName(settings.style) << "\n"
           << "Tempo: " << settings.bpm << " BPM\n"
           << "Meter: " << settings.meterNumerator << "/" << settings.meterDenominator << "\n"
           << "Key: " << (brief.requestedKey.isNotEmpty() ? brief.requestedKey : "Not specified") << "\n"
           << "Scale: " << (brief.requestedScale.isNotEmpty() ? brief.requestedScale : "Not specified") << "\n"
           << "Scale policy: " << (settings.scalePitchClasses.isEmpty() ? "No scale imposed; tradition-specific grammar remains open for review." : "Explicit scale constraint applied.") << "\n"
           << "Section count: " << settings.sectionCount << "\n"
           << "Bars per section: " << settings.barsPerSection << "\n"
           << "Section length beats: " << juce::String(settings.meterNumerator * 4.0 / settings.meterDenominator * settings.barsPerSection, 3) << "\n"
           << "ARRANGEMENT_ROLE_DATA_V1\n";
    for (const auto& track : arrangement.tracks)
    {
        if (track.notes.empty() || track.notes.size() > 2048)
            return "BOSS-1 arrangement proposal rejected: role track is empty or exceeds the FI note limit.";
        report << "ROLE," << static_cast<int>(track.role) << "," << track.midiChannel << ","
               << track.name << "\n";
        for (const auto& note : track.notes)
            report << "NOTE," << note.pitch << "," << note.velocity << ","
                   << juce::String(note.startBeat, 3) << "," << juce::String(note.lengthBeats, 3) << "\n";
        report << "ROLE_END\n";
    }
    report << "ARRANGEMENT_ROLE_DATA_END\n"
           << "Review boundary: deterministic editable MIDI draft. BOSS-2 approval is required before FI applies it; "
              "regional authenticity and raga/tala grammar are not certified by this generator.";
    return report;
}


juce::String Boss1ComposerEngine::handleCommand(const OfficeMessage& command)
{
    if (command.payload.startsWithIgnoreCase("ARRANGEMENT REQUEST:"))
        return buildArrangementProposal(command.payload);
    if (command.payload.startsWithIgnoreCase("FI TRACK REQUEST:"))
        return buildFiTrackMidiProposal(command.payload);
    if (command.payload.startsWithIgnoreCase("LYRICS|"))
    {
        juce::StringArray fields;
        fields.addTokens(command.payload, "|", {});
        if (fields.size() != 9)
            return "LYRICS syntax: LYRICS|key|scale|BPM|meter|style|language|lyrics|output.mid";
        CompositionBrief lyricBrief;
        lyricBrief.requestedKey = fields[1].trim();
        lyricBrief.requestedScale = fields[2].trim();
        lyricBrief.tempoBpm = fields[3].getDoubleValue();
        lyricBrief.tempoWasSpecified = lyricBrief.tempoBpm >= 30.0 && lyricBrief.tempoBpm <= 300.0;
        if (!parseMeter(fields[4], lyricBrief.meterNumerator,
                        lyricBrief.meterDenominator, lyricBrief.meterWasSpecified))
            return "BOSS-1 lyrics MIDI rejected: meter must be a valid numerator/denominator (for example 6/8).";
        lyricBrief.style = fields[5].trim();
        lyricBrief.language = fields[6].trim();
        juce::String error;
        const bool ok = Boss1MidiComposer::renderLyrics(lyricBrief, fields[7], lyricBrief.style,
                                                        juce::File(fields[8].trim()), error);
        return ok ? "BOSS-1 lyrics MIDI complete: " + error : "BOSS-1 lyrics MIDI failed: " + error;
    }
    if (command.payload.startsWithIgnoreCase("MIDI|"))
    {
        juce::StringArray fields;
        fields.addTokens(command.payload, "|", {});
        if (fields.size() != 6)
            return "MIDI command syntax: MIDI|key|scale|BPM|numerator/denominator|output.mid";
        CompositionBrief midiBrief;
        midiBrief.requestedKey = fields[1].trim();
        midiBrief.requestedScale = fields[2].trim();
        midiBrief.tempoBpm = fields[3].getDoubleValue();
        midiBrief.tempoWasSpecified = midiBrief.tempoBpm >= 30.0 && midiBrief.tempoBpm <= 300.0;
        if (!parseMeter(fields[4], midiBrief.meterNumerator,
                        midiBrief.meterDenominator, midiBrief.meterWasSpecified))
            return "BOSS-1 MIDI rejected: meter must be a valid numerator/denominator (for example 6/8).";
        juce::String error;
        const auto destination = juce::File(fields[5].trim());
        if (!Boss1MidiComposer::render(midiBrief, destination, error))
            return "BOSS-1 MIDI render failed: " + error;
        return "BOSS-1 MIDI render complete: " + destination.getFullPathName() + "\n" + error;
    }
    const auto brief = analyseBrief(command.payload);
    juce::String result;
    result << "BOSS-1 COMPOSITION PLAN\n"
           << "Objective: " << brief.objective << "\n"
           << "Style assessment: " << brief.style << "\n"
           << "Language: " << (brief.language.isNotEmpty() ? brief.language : "Not specified") << "\n"
           << "Tempo: " << (brief.tempoWasSpecified ? juce::String(brief.tempoBpm, 2) + " BPM" : "Not specified") << "\n"
           << "Meter: " << (brief.meterWasSpecified ? juce::String(brief.meterNumerator) + "/" + juce::String(brief.meterDenominator) : "Not specified") << "\n"
           << "Key: " << (brief.requestedKey.isNotEmpty() ? brief.requestedKey : "Not specified") << "\n"
           << "Scale: " << (brief.requestedScale.isNotEmpty() ? brief.requestedScale : "Not specified") << "\n"
           << "Constraints: " << brief.constraints << "\n"
           << "Section plan:\n  - " << brief.sectionPlan.joinIntoString("\n  - ") << "\n"
           << "Instrument-role map:\n  - " << listOrUnspecified(brief.instrumentRoles) << "\n"
           << "Planned deliverable: " << brief.deliverable << "\n";
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "MUSIC VIDYA CONTEXT USED\n" << knowledgeBase->contextFor(command.payload) << "\n";
    else
        result << "MUSIC VIDYA: unavailable; regional claims remain unverified.\n";
    result << "Execution boundary: this pass creates an explicit arrangement plan, not finished MIDI/audio. "
              "Tradition-specific patterns require reviewed source performances before being promoted to hard rules.";
    return result;
}

juce::String Boss1ComposerEngine::reportSubject(const OfficeMessage& command) const
{
    return "Composer plan prepared: " + command.subject;
}
}
