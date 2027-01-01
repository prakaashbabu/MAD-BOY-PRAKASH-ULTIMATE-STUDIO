#include "Boss2MusicRuleEngine.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace mbp::office {
namespace {
juce::String domainName(MusicRuleDomain x) {
    switch (x) {
        case MusicRuleDomain::Pitch: return "pitch";
        case MusicRuleDomain::Melody: return "melody";
        case MusicRuleDomain::Rhythm: return "rhythm";
        case MusicRuleDomain::Tala: return "tala";
        case MusicRuleDomain::Ornament: return "ornament";
        case MusicRuleDomain::Harmony: return "harmony";
        case MusicRuleDomain::Form: return "form";
        case MusicRuleDomain::Style: return "style";
        case MusicRuleDomain::Arrangement: return "arrangement";
        case MusicRuleDomain::Mix: return "mix";
    }
    return "melody";
}
juce::String strengthName(MusicRuleStrength x) {
    switch (x) {
        case MusicRuleStrength::Hard: return "hard";
        case MusicRuleStrength::Strong: return "strong";
        case MusicRuleStrength::Soft: return "soft";
        case MusicRuleStrength::Creative: return "creative";
    }
    return "soft";
}
juce::String styleName(MusicStyleId x) {
    switch (x) {
        case MusicStyleId::Hindustani: return "hindustani";
        case MusicStyleId::Odia: return "odia";
        case MusicStyleId::Sambalpuri: return "sambalpuri_kosli";
        case MusicStyleId::HindiFilm: return "hindi_film";
        case MusicStyleId::Bhajan: return "bhajan";
        case MusicStyleId::Ghazal: return "ghazal";
        case MusicStyleId::Custom: return "custom";
    }
    return "custom";
}
juce::String familyName(PresetFamily x) {
    switch (x) {
        case PresetFamily::FolkAcoustic: return "folk_acoustic";
        case PresetFamily::FolkDance: return "folk_dance";
        case PresetFamily::Devotional: return "devotional";
        case PresetFamily::Classical: return "classical";
        case PresetFamily::Ghazal: return "ghazal";
        case PresetFamily::Cinematic: return "cinematic";
        case PresetFamily::Hybrid: return "hybrid";
    }
    return "folk_acoustic";
}
juce::var ruleToVar(const MusicRule& r) {
    auto* o = new juce::DynamicObject();
    o->setProperty("id", r.id); o->setProperty("name", r.name);
    o->setProperty("description", r.description); o->setProperty("appliesTo", r.appliesTo);
    o->setProperty("rationale", r.rationale); o->setProperty("domain", domainName(r.domain));
    o->setProperty("strength", strengthName(r.strength)); o->setProperty("weight", r.weight);
    o->setProperty("enabled", r.enabled);
    return juce::var(o);
}
}

juce::var MusicPresetProfile::toVar() const {
    auto* o = new juce::DynamicObject();
    o->setProperty("id", id); o->setProperty("displayName", displayName);
    o->setProperty("style", style); o->setProperty("family", family);
    o->setProperty("description", description); o->setProperty("bpmMin", bpmMin);
    o->setProperty("bpmMax", bpmMax); o->setProperty("defaultBpm", defaultBpm);
    o->setProperty("numerator", numerator); o->setProperty("denominator", denominator);
    o->setProperty("rootPitchClass", rootPitchClass);
    juce::Array<juce::var> scaleValues;
    for (const auto pitchClass : scalePitchClasses) scaleValues.add(pitchClass);
    o->setProperty("scalePitchClasses", scaleValues);
    o->setProperty("leadRoles", leadRoles); o->setProperty("rhythmRoles", rhythmRoles);
    o->setProperty("supportRoles", supportRoles); o->setProperty("ornamentTags", ornamentTags);
    o->setProperty("grooveAmount", grooveAmount); o->setProperty("ornamentDensity", ornamentDensity);
    o->setProperty("humanizeAmount", humanizeAmount); o->setProperty("lowEndWeight", lowEndWeight);
    o->setProperty("acousticWeight", acousticWeight); o->setProperty("reverbAmount", reverbAmount);
    o->setProperty("generationPolicy", generationPolicy);
    return juce::var(o);
}

Boss2MusicRuleEngine::Boss2MusicRuleEngine() { buildRules(); }

void Boss2MusicRuleEngine::buildRules() {
    auto add = [this](const char* id, const char* name, const char* description,
                      const char* applies, const char* rationale, MusicRuleDomain domain,
                      MusicRuleStrength strength, double weight) {
        ruleCatalog.push_back({id, name, description, applies, rationale, domain, strength, weight, true});
    };
    add("PIT-001","Pitch-class normalization","Normalize note pitch classes into the 0..11 octave-independent range.","all","Octave changes must not alter pitch-class membership.",MusicRuleDomain::Pitch,MusicRuleStrength::Hard,1.0);
    add("PIT-002","Configured scale membership","Prefer notes belonging to the selected preset scale; passing notes require explicit creative permission.","scale_based","A scale is a generation constraint, not a universal definition of a raga.",MusicRuleDomain::Pitch,MusicRuleStrength::Strong,0.9);
    add("MEL-001","Phrase contour","Build phrases with a readable rise, fall, arch or call-response contour.","melody","Contour creates identity and makes phrases memorable.",MusicRuleDomain::Melody,MusicRuleStrength::Soft,0.55);
    add("MEL-002","Motif recurrence","Reuse a short motif with controlled variation across related phrases.","melody","Recognition plus variation gives coherence without copying a source song.",MusicRuleDomain::Melody,MusicRuleStrength::Soft,0.55);
    add("MEL-003","Phrase breathing space","Leave phrase gaps where lead instrument or singer needs breath.","vocal_or_wind","Phrase length must respect performer and instrument capabilities.",MusicRuleDomain::Melody,MusicRuleStrength::Strong,0.75);
    add("RHY-001","Tempo bounds","Generated tempo must remain within the selected preset's declared BPM range.","preset","Preset ranges are starting points and remain user-adjustable.",MusicRuleDomain::Rhythm,MusicRuleStrength::Strong,0.8);
    add("RHY-002","Grid alignment","Place core rhythmic events on the selected beat/subdivision grid; allow intentional swing offsets.","rhythm","Grid is a timing reference, not a demand for mechanical quantization.",MusicRuleDomain::Rhythm,MusicRuleStrength::Soft,0.5);
    add("TAL-001","Cycle boundary","Phrase and percussion patterns should resolve or intentionally cross the selected cycle boundary.","metered_music","Cycle awareness helps accents and cadences land musically.",MusicRuleDomain::Tala,MusicRuleStrength::Strong,0.8);
    add("TAL-002","Accent hierarchy","Keep primary, secondary and weak beats distinguishable.","metered_music","Accent hierarchy creates groove and prevents flat repetition.",MusicRuleDomain::Tala,MusicRuleStrength::Soft,0.5);
    add("ORN-001","Ornament budget","Ornament density must suit style, tempo and instrument articulation.","ornamented_lead","Too many ornaments can obscure the core melody.",MusicRuleDomain::Ornament,MusicRuleStrength::Soft,0.45);
    add("ORN-002","Ornament feasibility","Do not generate bends, slides or rapid turns beyond the selected instrument's capabilities.","instrument_aware","Articulation must be playable or mapped to an expressive patch.",MusicRuleDomain::Ornament,MusicRuleStrength::Strong,0.8);
    add("HAR-001","Harmony supports melody","Chord tones and bass movement should support, not overwrite, the lead phrase.","arrangement","A melody-first arrangement preserves the tune's identity.",MusicRuleDomain::Harmony,MusicRuleStrength::Soft,0.55);
    add("HAR-002","Drone compatibility","When a drone is selected, avoid bass/chord motion that unintentionally conflicts with its tonal centre.","drone_based","Sustained tonal reference changes the acceptable harmonic tension.",MusicRuleDomain::Harmony,MusicRuleStrength::Strong,0.7);
    add("FOR-001","Section contrast","Intro, hook, verse, interlude and outro should have deliberate energy contrast.","song_form","Contrast supports listener attention and arrangement development.",MusicRuleDomain::Form,MusicRuleStrength::Soft,0.5);
    add("STY-001","Style identity","Use style-specific roles, rhythmic feel and articulation as a coordinated profile.","style_profile","A style is a bundle of interacting traits, not one instrument or tempo.",MusicRuleDomain::Style,MusicRuleStrength::Strong,0.8);
    add("STY-002","Tradition confidence","Mark uncertain regional conventions as configurable hypotheses until verified by a trusted performance corpus.","regional_style","Avoid presenting one local variant as a universal tradition rule.",MusicRuleDomain::Style,MusicRuleStrength::Hard,1.0);
    add("ARR-001","Role separation","Lead, rhythmic foundation, bass and support layers must have non-conflicting roles.","multitrack","Arrangement clarity improves intelligibility and preset routing.",MusicRuleDomain::Arrangement,MusicRuleStrength::Strong,0.75);
    add("ARR-002","Dynamic progression","Build or release density across sections rather than keeping every layer at full intensity.","song_form","Dynamic shape gives the arrangement a sense of journey.",MusicRuleDomain::Arrangement,MusicRuleStrength::Soft,0.5);
    add("MIX-001","Headroom reserve","Keep sufficient peak headroom before final limiting or loudness processing.","mix","Prevent avoidable clipping during later processing.",MusicRuleDomain::Mix,MusicRuleStrength::Strong,0.75);
    add("CRE-001","Controlled novelty","Allow motif mutation, rhythmic displacement and timbral swaps while preserving selected identity constraints.","creative_generation","Creativity should explore inside declared boundaries and expose its deviations.",MusicRuleDomain::Melody,MusicRuleStrength::Creative,0.35);
}

std::vector<MusicRule> Boss2MusicRuleEngine::rulesFor(MusicRuleDomain d) const {
    std::vector<MusicRule> out;
    for (const auto& r : ruleCatalog) if (r.domain == d && r.enabled) out.push_back(r);
    return out;
}

MusicPresetProfile Boss2MusicRuleEngine::buildPreset(const MusicPresetRequest& request) const {
    MusicPresetProfile p;
    p.style = styleName(request.style); p.family = familyName(request.family);
    p.rootPitchClass = ((request.rootPitchClass % 12) + 12) % 12;
    p.numerator = juce::jlimit(1, 16, request.numerator);
    p.denominator = (request.denominator == 1 || request.denominator == 2 || request.denominator == 4 || request.denominator == 8 || request.denominator == 16) ? request.denominator : 4;
    p.scalePitchClasses = {0,2,4,5,7,9,11};
    p.bpmMin = 80.0; p.bpmMax = 120.0;
    p.defaultBpm = std::isfinite(request.targetBpm)
        ? juce::jlimit(p.bpmMin, p.bpmMax, request.targetBpm) : 100.0;
    p.leadRoles.add("lead_melody"); p.rhythmRoles.add("primary_percussion");
    p.supportRoles.add("bass"); p.supportRoles.add("harmonic_support");
    p.generationPolicy = "Rule-guided generation; regional conventions remain editable and confidence-tagged.";

    if (request.style == MusicStyleId::Sambalpuri) {
        p.displayName = "Sambalpuri/Kosli";
        p.description = "Regional folk starting profile; tune groove and instrumentation to the chosen local sub-style.";
        p.bpmMin = 90.0; p.bpmMax = 125.0;
        p.leadRoles = {"muhuri_or_vocal", "flute_response"};
        p.rhythmRoles = {"dhol", "madal", "nishan_optional", "tasha_optional", "gini_jhanjh"};
        p.supportRoles = {"folk_bass", "drone_or_harmonium", "call_response_vocals"};
        p.ornamentTags = {"short_turns", "slides_if_patch_supports"};
        p.grooveAmount = 0.78; p.ornamentDensity = 0.42; p.humanizeAmount = 0.28;
        p.lowEndWeight = 0.68; p.acousticWeight = 0.78; p.reverbAmount = 0.22;
    } else if (request.style == MusicStyleId::Odia) {
        p.displayName = "Odia";
        p.description = "Odia music profile with configurable devotional, classical and contemporary branches.";
        p.bpmMin = 65.0; p.bpmMax = 118.0;
        p.leadRoles = {"vocal", "mardala_or_melodic_lead"};
        p.rhythmRoles = {"mardala", "regional_percussion"};
        p.supportRoles = {"harmonium_or_drone", "flute_response", "bass_optional"};
        p.ornamentTags = {"phrase_ornaments", "style_dependent_gamak"};
        p.grooveAmount = 0.58; p.ornamentDensity = 0.48; p.acousticWeight = 0.82;
    } else if (request.style == MusicStyleId::Hindustani) {
        p.displayName = "Hindustani";
        p.description = "Raga-aware profile; exact raga grammar must be supplied as a separate validated rule set.";
        p.bpmMin = 30.0; p.bpmMax = 180.0;
        p.leadRoles = {"vocal_or_instrumental_alap"};
        p.rhythmRoles = {"tabla_or_selected_tala"};
        p.supportRoles = {"tanpura_drone", "harmonium_support"};
        p.ornamentTags = {"meend", "gamak", "murki", "taan"};
        p.grooveAmount = 0.3; p.ornamentDensity = 0.72; p.acousticWeight = 0.9; p.reverbAmount = 0.3;
    } else if (request.style == MusicStyleId::Ghazal) {
        p.displayName = "Ghazal";
        p.description = "Lyric-led intimate profile; prosody and vocal phrasing take priority.";
        p.bpmMin = 55.0; p.bpmMax = 105.0;
        p.leadRoles = {"expressive_vocal"};
        p.rhythmRoles = {"tabla_or_light_percussion"};
        p.supportRoles = {"harmonium", "strings_or_flute", "soft_bass"};
        p.ornamentTags = {"subtle_meend", "phrase_grace"};
        p.grooveAmount = 0.35; p.ornamentDensity = 0.38; p.humanizeAmount = 0.32; p.reverbAmount = 0.34;
    } else if (request.style == MusicStyleId::Bhajan) {
        p.displayName = "Bhajan";
        p.description = "Sing-along devotional profile with clear refrain and response arrangement.";
        p.bpmMin = 65.0; p.bpmMax = 125.0;
        p.leadRoles = {"lead_vocal", "group_response"};
        p.rhythmRoles = {"dholak_or_mardala", "manjira_or_gini"};
        p.supportRoles = {"harmonium", "tanpura_or_drone", "bass_optional"};
        p.ornamentTags = {"simple_turns", "call_response"};
        p.grooveAmount = 0.52; p.ornamentDensity = 0.3;
    } else if (request.style == MusicStyleId::HindiFilm) {
        p.displayName = "Hindi Film";
        p.description = "Section-driven cinematic song profile with flexible acoustic and electronic layers.";
        p.bpmMin = 60.0; p.bpmMax = 150.0;
        p.leadRoles = {"lead_vocal", "counter_melody"};
        p.rhythmRoles = {"drum_kit", "hand_percussion"};
        p.supportRoles = {"chords", "bass", "strings_or_pads"};
        p.ornamentTags = {"hook_variation", "fills"};
        p.grooveAmount = 0.62; p.ornamentDensity = 0.35; p.acousticWeight = 0.42; p.reverbAmount = 0.28;
    } else {
        p.displayName = "Custom";
        p.description = "User-defined style profile; no regional convention is assumed.";
        p.bpmMin = 40.0; p.bpmMax = 200.0;
    }

    if (request.family == PresetFamily::FolkDance) {
        p.grooveAmount = juce::jmax(p.grooveAmount, 0.72);
        p.rhythmRoles.addIfNotAlreadyThere("dance_accent_layer");
    } else if (request.family == PresetFamily::Devotional) {
        p.reverbAmount = juce::jmax(p.reverbAmount, 0.28);
        p.supportRoles.addIfNotAlreadyThere("group_response");
    } else if (request.family == PresetFamily::Cinematic) {
        p.acousticWeight = juce::jmin(p.acousticWeight, 0.55);
        p.supportRoles.addIfNotAlreadyThere("strings_or_pads");
    } else if (request.family == PresetFamily::Ghazal) {
        p.ornamentDensity = juce::jmin(p.ornamentDensity, 0.45);
    }
    const auto requestedBpm = std::isfinite(request.targetBpm) ? request.targetBpm : 100.0;
    p.defaultBpm = juce::jlimit(p.bpmMin, p.bpmMax, requestedBpm);
    p.id = "B2-" + p.style + "-" + p.family + "-" + juce::String(p.numerator) + "x" + juce::String(p.denominator);
    return p;
}

RagaScaleCandidateResult Boss2MusicRuleEngine::recognizeRagaScaleCandidate(
    const std::vector<MusicNoteEvent>& events, int tonicPitchClass) const
{
    RagaScaleCandidateResult result;
    result.tonicPitchClass = tonicPitchClass;
    result.evidenceTitle = "NCERT – Rāga and Tāla";
    result.evidenceUrl = "https://ncert.nic.in/textbook/pdf/iemr108.pdf";
    result.evidenceScope = "Introductory raga framework and classification only; this citation does not validate "
        "the illustrative swara-set templates below.";
    result.limitation = "Scale-family candidate from MIDI pitch-class frequency only. It does not establish "
        "aroha/avaroha, pakad, vadi-samvadi, nyas, gamak, meend, shruti, time association or performance tradition. "
        "Tonic must be supplied; verify against a source-backed bandish/recording and qualified performer.";

    if (events.size() < 16 || tonicPitchClass < 0 || tonicPitchClass > 11)
        return result;

    struct ScaleCandidate
    {
        const char* name;
        std::vector<int> intervals;
    };
    // Common illustrative swara-set fingerprints, not complete raga definitions.
    static const ScaleCandidate candidates[] = {
        { "Bhupali / Bhoop", { 0, 2, 4, 7, 9 } },
        { "Yaman", { 0, 2, 4, 6, 7, 9, 11 } },
        { "Bilawal", { 0, 2, 4, 5, 7, 9, 11 } },
        { "Kafi", { 0, 2, 3, 5, 7, 9, 10 } },
        { "Bhairav", { 0, 1, 4, 5, 7, 8, 11 } },
        { "Khamaj", { 0, 2, 4, 5, 7, 9, 10, 11 } }
    };

    std::array<double, 12> weights {};
    double totalWeight = 0.0;
    for (const auto& event : events)
    {
        if (event.midiNote < 0 || event.midiNote > 127
            || !std::isfinite(event.beat) || event.beat < 0.0
            || !std::isfinite(event.durationBeats) || event.durationBeats <= 0.0
            || event.velocity < 1 || event.velocity > 127)
            return result;
        const int pitchClass = ((event.midiNote - tonicPitchClass) % 12 + 12) % 12;
        const double weight = juce::jlimit(0.05, 8.0, event.durationBeats)
            * (0.35 + 0.65 * static_cast<double>(event.velocity) / 127.0);
        weights[static_cast<std::size_t>(pitchClass)] += weight;
        totalWeight += weight;
    }
    if (totalWeight <= 0.0)
        return result;

    int distinctPitchClasses = 0;
    for (const auto value : weights)
        if (value > 0.0)
            ++distinctPitchClasses;
    if (distinctPitchClasses < 3)
        return result;

    struct Ranked { const ScaleCandidate* candidate; double score; double inScale; };
    std::vector<Ranked> ranked;
    ranked.reserve(std::size(candidates));
    for (const auto& candidate : candidates)
    {
        double inScaleWeight = 0.0;
        for (const auto interval : candidate.intervals)
            inScaleWeight += weights[static_cast<std::size_t>(interval)];
        const double inScale = inScaleWeight / totalWeight;
        const double observedCoverage = static_cast<double>(distinctPitchClasses)
            / static_cast<double>(candidate.intervals.size());
        const double score = juce::jlimit(0.0, 1.0, 0.75 * inScale + 0.25 * observedCoverage);
        ranked.push_back({ &candidate, score, inScale });
    }
    std::sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b)
    {
        return a.score > b.score;
    });
    if (ranked.empty())
        return result;

    const auto& best = ranked.front();
    const double second = ranked.size() > 1 ? ranked[1].score : 0.0;
    result.candidateName = best.candidate->name;
    for (const auto interval : best.candidate->intervals)
        result.scalePitchClasses.add((tonicPitchClass + interval) % 12);
    for (const auto value : weights)
        result.pitchClassWeights.add(value / totalWeight);
    result.inScaleRatio = best.inScale;
    result.confidence = best.score;
    result.runnerUpGap = juce::jmax(0.0, best.score - second);
    // Require a strong in-set ratio and a meaningful margin; otherwise abstain.
    result.candidateAvailable = best.inScale >= 0.88 && result.runnerUpGap >= 0.025;
    if (!result.candidateAvailable)
        result.limitation << " No sufficiently distinct scale candidate passed the 0.88 in-scale / 0.025 margin gate.";
    return result;
}

TalaRecognitionResult Boss2MusicRuleEngine::recognizeTalaFromPercussion(
    const std::vector<MusicNoteEvent>& events, double beatZero) const
{
    TalaRecognitionResult result;
    result.evidenceTitle = "NCERT – Taal or Talam and Raga or Ragam in Indian Music";
    result.evidenceUrl = "https://ncert.nic.in/textbook/pdf/fekr108.pdf";
    result.limitation = "Provisional MIDI accent-pattern candidate only. Requires a percussion-only track "
        "and caller-supplied sam alignment; it does not identify bols, gharana/local variants, layakari "
        "or raga. Human/performance verification is required.";

    if (events.empty() || !std::isfinite(beatZero))
        return result;

    struct Candidate
    {
        const char* name;
        int beats;
        std::vector<int> divisions;
        std::vector<int> taali;
        int khali;
    };
    static const Candidate candidates[] = {
        { "Keharwa", 8, { 0, 4 }, { 0, 4 }, -1 },
        { "Dadra", 6, { 0, 3 }, { 0, 3 }, -1 },
        { "Rupak", 7, { 0, 3, 5 }, { 3, 5 }, 0 },
        { "Jhaptal", 10, { 0, 2, 5, 7 }, { 0, 2, 7 }, 5 },
        { "Teentaal", 16, { 0, 4, 8, 12 }, { 0, 4, 12 }, 8 }
    };

    int lastBeat = -1;
    std::vector<std::pair<int, int>> aligned;
    aligned.reserve(events.size());
    for (const auto& event : events)
    {
        if (!std::isfinite(event.beat) || event.beat < beatZero
            || event.velocity < 1 || event.velocity > 127)
            return result;
        const double relative = event.beat - beatZero;
        const int beat = juce::roundToInt(relative);
        if (std::abs(relative - static_cast<double>(beat)) > 0.18)
            continue; // off-grid ornament/fill; not used as a tala accent
        aligned.emplace_back(beat, event.velocity);
        lastBeat = juce::jmax(lastBeat, beat);
    }

    double bestScore = 0.0;
    const Candidate* best = nullptr;
    for (const auto& candidate : candidates)
    {
        const int cycles = (lastBeat + 1) / candidate.beats;
        if (cycles < 3)
            continue; // avoid a confident guess from one short phrase

        std::vector<double> beatEnergy(static_cast<std::size_t>(candidate.beats), 0.0);
        std::vector<int> beatCount(static_cast<std::size_t>(candidate.beats), 0);
        for (const auto& item : aligned)
        {
            const auto index = static_cast<std::size_t>(item.first % candidate.beats);
            beatEnergy[index] += item.second;
            ++beatCount[index];
        }
        for (int beat = 0; beat < candidate.beats; ++beat)
            if (beatCount[static_cast<std::size_t>(beat)] > 0)
                beatEnergy[static_cast<std::size_t>(beat)] /=
                    static_cast<double>(beatCount[static_cast<std::size_t>(beat)]);

        double strong = 0.0;
        for (const auto beat : candidate.taali)
            strong += beatEnergy[static_cast<std::size_t>(beat)];
        strong /= static_cast<double>(candidate.taali.size());

        double weak = 0.0;
        int weakCount = 0;
        for (int beat = 0; beat < candidate.beats; ++beat)
        {
            if (std::find(candidate.taali.begin(), candidate.taali.end(), beat) != candidate.taali.end())
                continue;
            weak += beatEnergy[static_cast<std::size_t>(beat)];
            ++weakCount;
        }
        if (weakCount > 0)
            weak /= static_cast<double>(weakCount);

        double cycleConsistency = 0.0;
        int compared = 0;
        for (const auto beat : candidate.taali)
        {
            std::vector<double> cycleEnergy(static_cast<std::size_t>(cycles), 0.0);
            for (const auto& item : aligned)
            {
                if ((item.first % candidate.beats) == beat)
                {
                    const auto cycle = static_cast<std::size_t>(item.first / candidate.beats);
                    if (cycle < cycleEnergy.size())
                        cycleEnergy[cycle] = juce::jmax(cycleEnergy[cycle], static_cast<double>(item.second));
                }
            }
            double mean = 0.0;
            for (const auto value : cycleEnergy)
                mean += value;
            mean /= static_cast<double>(cycles);
            double variance = 0.0;
            for (const auto value : cycleEnergy)
            {
                const auto difference = value - mean;
                variance += difference * difference;
            }
            variance /= static_cast<double>(cycles);
            const double deviation = std::sqrt(variance);
            cycleConsistency += juce::jlimit(0.0, 1.0, 1.0 - deviation / 127.0);
            ++compared;
        }
        cycleConsistency = compared > 0 ? cycleConsistency / compared : 0.0;
        const double accentSeparation = juce::jlimit(0.0, 1.0, (strong - weak + 24.0) / 127.0);
        const double score = juce::jlimit(0.0, 1.0,
            0.78 * accentSeparation + 0.22 * cycleConsistency);
        if (score > bestScore)
        {
            bestScore = score;
            best = &candidate;
        }
    }

    if (best == nullptr)
        return result;

    result.talaName = best->name;
    result.matras = best->beats;
    for (const auto beat : best->divisions)
        result.vibhagStarts.add(beat);
    for (const auto beat : best->taali)
        result.taaliMatras.add(beat);
    result.khaliMatra = best->khali;
    result.confidence = bestScore;
    result.recognized = bestScore >= 0.60;
    if (!result.recognized)
        result.limitation << " No candidate crossed the 0.60 confidence gate; treat the closest match as unclassified.";
    return result;
}

RagaGrammarCandidateResult Boss2MusicRuleEngine::recognizeRagaGrammar(
    const std::vector<MusicNoteEvent>& input, int tonicPitchClass) const
{
    RagaGrammarCandidateResult result;
    result.tonicPitchClass = tonicPitchClass;
    result.evidenceTitle = "NCERT Fine Arts: Rāga and Tāla (2026-27)";
    result.evidenceUrl = "https://ncert.nic.in/textbook/pdf/iemr108.pdf";
    result.limitation = "MIDI grammar candidate, not a definitive performance identification. Equal-tempered MIDI cannot verify shruti, meend, gamak, intonation, time/rasa, gharana or regional oral variants. Confirm against an identified recording and a qualified tradition bearer.";
    if (input.size() < 12 || tonicPitchClass < 0 || tonicPitchClass > 11)
        return result;

    struct Grammar
    {
        const char* name;
        std::vector<int> scale, aroha, avaroha, pakad;
        int vadi, samvadi;
    };
    // Only directional phrases documented in the cited teaching/reference
    // material are used here. These are recognition templates, not exhaustive
    // gharana-specific bandish grammars.
    static const Grammar grammars[] = {
        { "Bhoop / Bhupali", {0,2,4,7,9}, {0,2,4,7,9,0}, {0,9,7,4,2,0},
          {0,2,4,7,9,7,4,2,0}, -1, -1 },
        { "Alhaiya Bilawal", {0,2,4,5,7,9,11}, {0,4,2,4,7,9,11,0},
          {0,11,9,7,9,11,9,7,5,4,5,2,0}, {4,2,4,7,9,11,0}, 9, 4 },
        { "Yaman", {0,2,4,6,7,9,11}, {11,2,4,6,9,11,0},
          {0,11,9,7,6,4,2,0}, {11,2,4,2,0,7,6,4,2,0}, 4, 11 }
    };

    std::vector<MusicNoteEvent> events = input;
    for (const auto& e : events)
        if (e.midiNote < 0 || e.midiNote > 127 || !std::isfinite(e.beat)
            || e.beat < 0.0 || !std::isfinite(e.durationBeats)
            || e.durationBeats <= 0.0 || e.velocity < 1 || e.velocity > 127)
            return result;
    std::stable_sort(events.begin(), events.end(), [](const auto& a, const auto& b)
    { return a.beat < b.beat; });

    struct Ranked { const Grammar* grammar; double scale, up, down, pakad, vadi, score; };
    std::vector<Ranked> ranked;
    for (const auto& grammar : grammars)
    {
        std::array<bool,12> allowed {};
        for (const auto n : grammar.scale) allowed[static_cast<std::size_t>(n)] = true;
        double totalWeight = 0.0, inScaleWeight = 0.0, vadiWeight = 0.0;
        for (const auto& e : events)
        {
            const int pc = ((e.midiNote - tonicPitchClass) % 12 + 12) % 12;
            const double w = juce::jlimit(0.05, 8.0, e.durationBeats)
                * (0.35 + 0.65 * static_cast<double>(e.velocity) / 127.0);
            totalWeight += w;
            if (allowed[static_cast<std::size_t>(pc)]) inScaleWeight += w;
            if (grammar.vadi >= 0 && pc == grammar.vadi) vadiWeight += w;
        }
        const double scale = totalWeight > 0.0 ? inScaleWeight / totalWeight : 0.0;
        int upMatches = 0, upPossible = 0, downMatches = 0, downPossible = 0;
        std::vector<int> observed;
        observed.reserve(events.size());
        for (const auto& e : events)
            observed.push_back(((e.midiNote - tonicPitchClass) % 12 + 12) % 12);
        for (std::size_t i=1;i<events.size();++i)
        {
            const int a=observed[i-1], b=observed[i];
            if (events[i].midiNote > events[i-1].midiNote)
            {
                ++upPossible;
                for(std::size_t j=1;j<grammar.aroha.size();++j)
                    if(grammar.aroha[j-1]==a && grammar.aroha[j]==b){++upMatches;break;}
            }
            else if(events[i].midiNote < events[i-1].midiNote)
            {
                ++downPossible;
                for(std::size_t j=1;j<grammar.avaroha.size();++j)
                    if(grammar.avaroha[j-1]==a && grammar.avaroha[j]==b){++downMatches;break;}
            }
        }
        const double up=upPossible?static_cast<double>(upMatches)/upPossible:0.0;
        const double down=downPossible?static_cast<double>(downMatches)/downPossible:0.0;
        int bestPhrase=0, current=0, lastIndex=-4;
        for(std::size_t i=0;i<observed.size();++i)
        {
            if(observed[i]==grammar.pakad[static_cast<std::size_t>(current)])
            {
                if(current==0 || static_cast<int>(i)-lastIndex<=3)
                { ++current;lastIndex=static_cast<int>(i); }
                else { current=1;lastIndex=static_cast<int>(i); }
                bestPhrase=juce::jmax(bestPhrase,current);
                if(current==static_cast<int>(grammar.pakad.size()))current=0;
            }
        }
        const double pakad=static_cast<double>(bestPhrase)/grammar.pakad.size();
        const double vadi=grammar.vadi>=0 && totalWeight>0.0
            ? juce::jlimit(0.0,1.0,(vadiWeight/totalWeight)*4.0) : 0.0;
        const double score=grammar.vadi>=0
            ? 0.25*scale+0.20*up+0.20*down+0.25*pakad+0.10*vadi
            : (0.25*scale+0.20*up+0.20*down+0.25*pakad)/0.90;
        ranked.push_back({&grammar,scale,up,down,pakad,vadi,score});
    }
    std::sort(ranked.begin(),ranked.end(),[](const Ranked& a,const Ranked& b){return a.score>b.score;});
    if(ranked.empty())return result;
    const auto& best=ranked.front();
    result.candidateName=best.grammar->name;
    result.scaleCompatibility=best.scale;
    result.arohaCoverage=best.up;
    result.avarohaCoverage=best.down;
    result.pakadMatch=best.pakad;
    result.vadiProminence=best.vadi;
    result.confidence=best.score;
    result.candidateAvailable=best.scale>=0.90 && best.up>=0.35 && best.down>=0.35
        && best.pakad>=0.55 && (ranked.size()==1 || best.score-ranked[1].score>=0.06);
    if(!result.candidateAvailable)
        result.limitation << " No raga grammar candidate met scale, directional movement, pakad and separation gates; report the scale family only.";
    return result;
}

LayakariRecognitionResult Boss2MusicRuleEngine::recognizeLayakari(
    const std::vector<MusicNoteEvent>& events, double beatZero) const
{
    LayakariRecognitionResult result;
    result.limitation = "Onset-grid estimate from beat-positioned MIDI only; it does not identify tabla/pakhawaj bols, tihai structure, theka variants or performer intent.";
    if(events.size()<8 || !std::isfinite(beatZero))return result;
    for(const auto& e:events)
        if(!std::isfinite(e.beat) || e.beat<beatZero || !std::isfinite(e.durationBeats)
           || e.durationBeats<=0.0 || e.velocity<1 || e.velocity>127)return result;

    for(int ratio=1;ratio<=4;++ratio)
    {
        int hits=0;
        std::array<bool,4> phases {};
        for(const auto& e:events)
        {
            const double position=(e.beat-beatZero)*ratio;
            const double nearest=std::round(position);
            if(std::abs(position-nearest)<=0.08)
            {
                ++hits;
                const auto phase=static_cast<int>(std::llround(nearest))%ratio;
                phases[static_cast<std::size_t>(phase)]=true;
            }
        }
        const double confidence=static_cast<double>(hits)/events.size();
        int distinct=0;for(int i=0;i<ratio;++i)if(phases[static_cast<std::size_t>(i)])++distinct;
        if(confidence>=0.82 && (ratio==1 || distinct>=2))
        {
            result.subdivisionRatio=ratio;
            result.observedSubdivisions=distinct;
            result.confidence=confidence;
            result.recognized=true;
            result.kind=ratio==1?LayakariKind::Barabar:ratio==2?LayakariKind::Dugun:
                ratio==3?LayakariKind::Tigun:LayakariKind::Chaugun;
            return result;
        }
    }
    result.limitation << " No barabar/dugun/tigun/chaugun grid reached the 0.82 alignment threshold.";
    return result;
}

MusicEvaluation Boss2MusicRuleEngine::evaluateMelody(const std::vector<MusicNoteEvent>& notes,
                                                       const MusicPresetProfile& preset) const {
    MusicEvaluation result;
    if (notes.empty()) {
        result.findings.add({ "MEL-EMPTY", "Melody contains no note events.", "Generate or import a non-empty melody.", MusicRuleStrength::Hard, 100.0 });
        result.compliance = 0.0; result.hardViolation = true; return result;
    }
    double penalty = 0.0;
    for (const auto& n : notes) {
        const int pc = ((n.midiNote % 12) + 12) % 12;
        if (n.midiNote < 0 || n.midiNote > 127
            || !std::isfinite(n.beat) || !std::isfinite(n.durationBeats)
            || n.durationBeats <= 0.0 || n.beat < 0.0
            || n.velocity < 1 || n.velocity > 127) {
            result.findings.add({ "PIT-001", "Invalid MIDI note, beat position or duration.", "Keep MIDI note in 0..127, beat >= 0 and duration > 0.", MusicRuleStrength::Hard, 100.0 });
            result.hardViolation = true; penalty += 100.0; break;
        }
        bool inScale = false;
        for (auto scalePc : preset.scalePitchClasses) {
            const int expected = ((preset.rootPitchClass + scalePc) % 12 + 12) % 12;
            if (pc == expected) { inScale = true; break; }
        }
        if (!inScale) {
            result.findings.add({ "PIT-002", "A note falls outside the configured preset scale.", "Confirm the note is intentional; mark it as a passing/expressive note or revise it.", MusicRuleStrength::Strong, 8.0 });
            penalty += 8.0;
        }
    }
    if (!std::isfinite(preset.bpmMin) || !std::isfinite(preset.bpmMax)
        || !std::isfinite(preset.defaultBpm) || preset.bpmMin <= 0.0
        || preset.bpmMax < preset.bpmMin
        || preset.defaultBpm < preset.bpmMin || preset.defaultBpm > preset.bpmMax) {
        result.findings.add({ "RHY-001", "Preset tempo is outside its declared BPM range.", "Choose a tempo inside the preset range or edit the range.", MusicRuleStrength::Strong, 10.0 });
        penalty += 10.0;
    }
    result.compliance = juce::jlimit(0.0, 100.0, 100.0 - penalty);
    result.creativityRoom = juce::jlimit(0.0, 1.0, 1.0 - (result.compliance / 200.0));
    return result;
}

juce::var Boss2MusicRuleEngine::exportRuleCatalog() const {
    auto* root = new juce::DynamicObject(); juce::Array<juce::var> rows;
    for (const auto& r : ruleCatalog) rows.add(ruleToVar(r));
    root->setProperty("schemaVersion", 1); root->setProperty("engine", "BOSS-2 Music Logic & Creative Rule Engine");
    root->setProperty("classification", "domain/strength/style-scope/weight");
    root->setProperty("rules", rows); return juce::var(root);
}
juce::var Boss2MusicRuleEngine::exportPreset(const MusicPresetProfile& p) const {
    auto value = p.toVar(); if (auto* o = value.getDynamicObject()) {
        o->setProperty("schemaVersion", 1); o->setProperty("presetSource", "BOSS-2 Music Rule Engine");
    }
    return value;
}
juce::String Boss2MusicRuleEngine::buildRuleReport(const MusicEvaluation& e) const {
    juce::String out = "BOSS-2 MUSIC RULE REPORT\nCompliance: " + juce::String(e.compliance, 1)
        + "%\nHard violation: " + juce::String(e.hardViolation ? "YES" : "NO")
        + "\nFindings: " + juce::String(e.findings.size());
    for (const auto& f : e.findings)
        out += "\n[" + f.ruleId + "] " + f.message + " -> " + f.recommendation;
    return out;
}
} // namespace mbp::office
