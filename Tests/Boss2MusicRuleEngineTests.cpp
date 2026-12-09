#include <JuceHeader.h>
#include "../Source/Office/Future/Boss2MusicRuleEngine.h"

class Boss2MusicRuleEngineTests final : public juce::UnitTest {
public:
    Boss2MusicRuleEngineTests() : UnitTest("BOSS-2 Music Logic, Classification and Preset Engine", "Office") {}
    void runTest() override {
        using namespace mbp::office;
        Boss2MusicRuleEngine engine;
        beginTest("Rules are classified by domain and strength");
        expect(engine.rules().size() >= 20);
        expect(!engine.rulesFor(MusicRuleDomain::Pitch).empty());
        expect(!engine.rulesFor(MusicRuleDomain::Style).empty());
        auto catalog = engine.exportRuleCatalog();
        expect(catalog.getDynamicObject() != nullptr);
        expect(catalog.getProperty("rules", {}).isArray());

        beginTest("Sambalpuri preset is structured for downstream preset generation");
        MusicPresetRequest request;
        request.style = MusicStyleId::Sambalpuri;
        request.family = PresetFamily::FolkDance;
        request.targetBpm = 108.0;
        request.rootPitchClass = 2;
        request.numerator = 6;
        request.denominator = 8;
        auto preset = engine.buildPreset(request);
        expect(preset.style == "sambalpuri_kosli");
        expect(preset.defaultBpm == 108.0);
        expect(preset.numerator == 6 && preset.denominator == 8);
        expect(preset.rhythmRoles.contains("dhol"));
        expect(preset.leadRoles.contains("muhuri_or_vocal"));
        auto presetData = engine.exportPreset(preset);
        expect(presetData.getDynamicObject() != nullptr);
        expect(presetData.getProperty("schemaVersion", 0) == 1);

        beginTest("Melody rule evaluation detects scale mismatch");
        std::vector<MusicNoteEvent> notes = {
            {62, 0.0, 1.0, 90}, {64, 1.0, 1.0, 90}, {66, 2.0, 1.0, 90}
        };
        auto evaluation = engine.evaluateMelody(notes, preset);
        expect(evaluation.compliance < 100.0);
        expect(!evaluation.findings.isEmpty());
        expect(engine.buildRuleReport(evaluation).contains("PIT-002"));

        beginTest("Invalid MIDI event is a hard violation");
        std::vector<MusicNoteEvent> invalid = {{140, 0.0, 1.0, 90}};
        auto bad = engine.evaluateMelody(invalid, preset);
        expect(bad.hardViolation);
        expectEquals(bad.compliance, 0.0);
    }
};
static Boss2MusicRuleEngineTests boss2MusicRuleEngineTests;
