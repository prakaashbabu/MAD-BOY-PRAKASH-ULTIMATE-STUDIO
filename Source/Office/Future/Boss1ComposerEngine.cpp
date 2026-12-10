#include "Boss1ComposerEngine.h"
#include "MusicVidyaKnowledgeBase.h"
#include "OfficeAdvancedServices.h"
#include <cmath>
#include <vector>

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
    return prefix.substring(space + 1).trim();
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

juce::String createFiDraftNotePayload(const CompositionBrief& brief, const juce::String& request)
{
    const juce::StringArray sharpKeys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const juce::StringArray flatKeys { "C", "DB", "D", "EB", "E", "F", "GB", "G", "AB", "A", "BB", "B" };
    auto key = brief.requestedKey.trim().toUpperCase();
    key = key.upToFirstOccurrenceOf(" ", false, false);
    int root = 0;
    for (int i = 0; i < 12; ++i)
        if (key == sharpKeys[i] || key == flatKeys[i]) { root = i; break; }

    std::vector<int> scale { 0, 2, 4, 5, 7, 9, 11 };
    if (brief.requestedScale.containsIgnoreCase("minor"))
        scale = { 0, 2, 3, 5, 7, 8, 10 };
    else if (brief.requestedScale.containsIgnoreCase("pentatonic"))
        scale = { 0, 2, 4, 7, 9 };
    // Regional labels never select a scale automatically; use only an explicit scale
    // request or a neutral provisional default that is clearly disclosed downstream.

    const bool bassRole = mentions(request, "bass");
    const int basePitch = bassRole ? 48 : (mentions(request, "high lead") ? 72 : 60);
    const int degrees[8] { 0, 2, 4, 2, 3, 4, 2, 1 };
    const int steps[8] { 0, 2, 4, 6, 8, 10, 12, 14 };
    juce::String payload;
    for (int bar = 0; bar < 4; ++bar)
        for (int i = 0; i < 8; ++i)
        {
            int degree = degrees[(i + bar) % 8];
            if (bar == 3 && i == 7) degree = 0;
            const int pitch = juce::jlimit(0, 127, basePitch + root + scale[static_cast<size_t>(degree % static_cast<int>(scale.size()))]);
            const int velocity = juce::jlimit(1, 127, 88 + ((bar + i) % 4) * 5);
            const double start = bar * 4.0 + steps[i] * 0.25;
            if (payload.isNotEmpty()) payload << ";";
            payload << pitch << "," << velocity << "," << juce::String(start, 2) << ",0.5";
        }
    return payload;
}

}

Boss1ComposerEngine::Boss1ComposerEngine(OfficeCore& office,
                                         const MusicVidyaKnowledgeBase* knowledge) noexcept
    : OfficeWorker(office, MemberId::Boss1Composer), knowledgeBase(knowledge) {}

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
        brief.constraints = "Identify the Sambalpuri/Kosli sub-style, district/community and performance context; "
            "do not infer a pentatonic scale, Dulduli/Dalkhai/Karma groove or fixed theka from the language label. "
            "Keep each variant separate and require source-linked performer review before promoting patterns to rules. "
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

    // Support both "BPM 115" and "115 BPM" without treating the word
    // before BPM as a numeric value.
    auto bpmText = valueAfter(text, "bpm");
    if (bpmText.isEmpty())
        bpmText = numericBefore(text, "bpm");
    if (bpmText.isEmpty())
        bpmText = valueAfter(text, "tempo");
    if (bpmText.isNotEmpty())
    {
        const auto bpm = bpmText.getDoubleValue();
        if (std::isfinite(bpm) && bpm >= 30.0 && bpm <= 300.0)
        {
            brief.tempoBpm = bpm;
            brief.tempoWasSpecified = true;
        }
    }

    const auto slash = text.indexOfChar('/');
    if (slash > 0 && slash < text.length() - 1)
    {
        auto left = text.substring(juce::jmax(0, slash - 2), slash).trim();
        auto right = text.substring(slash + 1, juce::jmin(text.length(), slash + 3)).trim();
        const int numerator = left.getIntValue();
        const int denominator = right.getIntValue();
        if (numerator >= 1 && numerator <= 16
            && (denominator == 2 || denominator == 4 || denominator == 8 || denominator == 16))
        {
            brief.meterNumerator = numerator;
            brief.meterDenominator = denominator;
            brief.meterWasSpecified = true;
        }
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

juce::String Boss1ComposerEngine::handleCommand(const OfficeMessage& command)
{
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
        const auto meter = fields[4].trim();
        const auto slash = meter.indexOfChar('/');
        if (slash > 0)
        {
            lyricBrief.meterNumerator = meter.substring(0, slash).getIntValue();
            lyricBrief.meterDenominator = meter.substring(slash + 1).getIntValue();
            lyricBrief.meterWasSpecified = lyricBrief.meterNumerator > 0 && lyricBrief.meterDenominator > 0;
        }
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
        const auto meter = fields[4].trim();
        const auto slash = meter.indexOfChar('/');
        if (slash > 0)
        {
            midiBrief.meterNumerator = meter.substring(0, slash).getIntValue();
            midiBrief.meterDenominator = meter.substring(slash + 1).getIntValue();
            midiBrief.meterWasSpecified = midiBrief.meterNumerator > 0 && midiBrief.meterDenominator > 0;
        }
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
    if (mentions(command.payload, "sambalpuri") || mentions(command.payload, "kosli")
        || mentions(command.payload, "odia"))
        result << "REGIONAL AUTHENTICITY CHECKLIST\n"
               << "- Confirm the precise district/community, sub-style and language variety.\n"
               << "- Preserve lyric pronunciation, syllable stress, phrase breathing and call/response.\n"
               << "- Derive tala, accent map, bol and instrument articulation only from source-linked performances.\n"
               << "- Keep competing local variants separate; never average them into a fictional standard.\n"
               << "- Artist review packet must pass BOSS-3 evidence hash checks and named practitioner review.\n";
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "MUSIC VIDYA CONTEXT USED\n" << knowledgeBase->contextFor(command.payload) << "\n";
    else
        result << "MUSIC VIDYA: unavailable; regional claims remain unverified.\n";
    result << "Execution boundary: this pass creates an explicit arrangement plan and a deterministic four-bar MIDI draft. "
              "Tradition-specific patterns require reviewed source performances before being promoted to hard rules.";
    if (command.payload.startsWithIgnoreCase("FI TRACK REQUEST:"))
        result << "\nBOSS-1 DRAFT NOTES — deterministic proposal; BOSS-2 approval is required before it is applied to FI.\n"
               << "MBP_NOTES|" << createFiDraftNotePayload(brief, command.payload) << "\n"
               << "Unspecified key/scale use the provisional C/major working default. This draft is a neutral scaffold, not an artist-validated Odia/Sambalpuri composition.";
    return result;
}

juce::String Boss1ComposerEngine::reportSubject(const OfficeMessage& command) const
{
    return "Composer plan prepared: " + command.subject;
}
}
