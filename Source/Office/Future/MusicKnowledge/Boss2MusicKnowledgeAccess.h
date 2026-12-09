#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

#include "../Boss2MusicKnowledgeBase.h"
#include "../Boss2MusicRuleEngine.h"
#include "Boss2MusicFoundations.h"
#include "Boss2OdishaFolkKnowledge.h"
#include "Boss2RagaGrammar.h"
#include "Boss2TalaPattern.h"
#include "Boss2InstrumentCapabilities.h"
#include "Boss2OrnamentRules.h"
#include "Boss2CreativeMelody.h"

namespace mbp::office::music {

// Shared read-only gateway. BOSS-1 and BOSS-3 should consume this API rather
// than maintaining separate copies of BOSS-2's musical knowledge.
enum class MusicKnowledgeConsumer { Boss1Composer, Boss3Research };

class Boss2MusicKnowledgeAccess final {
public:
    static constexpr int schemaVersion = 1;

    static const Boss2MusicKnowledgeAccess& shared() noexcept;

    // Consumer permissions are deliberately read-only for both departments.
    bool canRead(MusicKnowledgeConsumer) const noexcept { return true; }
    bool canWrite(MusicKnowledgeConsumer) const noexcept { return false; }

    const Boss2MusicKnowledgeBase& curriculum() const noexcept { return curriculumData; }
    const mbp::office::Boss2MusicRuleEngine& ruleEngine() const noexcept { return ruleData; }
    const std::array<SwaraPosition, 12>& swaraPositions() const noexcept;
    const std::vector<TalaDefinition>& commonTalas() const;
    const std::vector<FolkInstrumentKnowledge>& sambalpuriInstruments() const;
    const std::vector<FolkFormKnowledge>& sambalpuriForms() const;
    const std::vector<FolkInstrumentKnowledge>& odissiInstruments() const;

    const RagaGrammarValidator& ragaValidator() const noexcept { return ragaRules; }
    const TalaPatternValidator& talaPatternValidator() const noexcept { return talaRules; }
    const InstrumentCapabilityChecker& instrumentChecker() const noexcept { return instrumentRules; }
    const OrnamentValidator& ornamentValidator() const noexcept { return ornamentRules; }
    const CreativeMelodyGenerator& melodyGenerator() const noexcept { return melodyRules; }

    // Stable, versioned interchange snapshot for diagnostics, research and
    // future serialization. Evidence/provenance labels are retained.
    juce::var exportSnapshot() const;
    juce::String schemaName() const { return "mbp.boss2.music-knowledge"; }

private:
    Boss2MusicKnowledgeAccess() = default;
    Boss2MusicKnowledgeBase curriculumData;
    mbp::office::Boss2MusicRuleEngine ruleData;
    RagaGrammarValidator ragaRules;
    TalaPatternValidator talaRules;
    InstrumentCapabilityChecker instrumentRules;
    OrnamentValidator ornamentRules;
    CreativeMelodyGenerator melodyRules;
};

} // namespace mbp::office::music
