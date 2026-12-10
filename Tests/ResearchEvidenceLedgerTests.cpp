#include <JuceHeader.h>
#include "../Source/Office/Future/ResearchEvidenceLedger.h"
class ResearchEvidenceLedgerTests final:public juce::UnitTest{
public:ResearchEvidenceLedgerTests():UnitTest("BOSS-3 Research Evidence Ledger","Office-BOSS3"){}
void runTest() override{
 using namespace mbp::office; beginTest("Evidence captures source hash, extraction and review events");
 auto root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MBP_EvidenceLedgerTest");
 root.deleteRecursively();root.createDirectory();auto src=root.getChildFile("lecture.txt");
 expect(src.replaceWithText("Dulduli rhythm and tala."));ResearchEvidenceLedger ledger(root.getChildFile("evidence.jsonl"));ResearchEvidenceRecord r;
 expect(ledger.recordSource(src,"text","UTF-8 extraction","Dulduli rhythm and tala.","No automated cultural verification.",&r));
 expect(r.evidenceId.isNotEmpty());expectEquals(r.sha256.length(),64);expectEquals(r.byteSize,src.getSize());
 auto knownAnswer=root.getChildFile("sha256-known-answer.txt");
 expect(knownAnswer.replaceWithText("abc"));
 ResearchEvidenceRecord knownRecord;
 expect(ledger.recordSource(knownAnswer,"text","UTF-8 extraction","abc","Known-answer fixture.",&knownRecord));
 expectEquals(knownRecord.sha256,juce::String("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 auto knownAnswer=root.getChildFile("sha256-known-answer.txt");
 expect(knownAnswer.replaceWithText("abc"));
 ResearchEvidenceRecord knownRecord;
 expect(ledger.recordSource(knownAnswer,"text","UTF-8 extraction","abc","Known-answer fixture.",&knownRecord));
 expectEquals(knownRecord.sha256,juce::String("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 expect(ledger.setReviewStatus(r.evidenceId,EvidenceReviewStatus::Accepted,"BOSS-2 reviewed."));
 auto rows=ledger.loadRecords();expectEquals(rows.size(),3);expectEquals(rows[0].getProperty("sha256",{}).toString(),r.sha256);
 expectEquals(static_cast<int>(rows[1].getProperty("reviewStatus",-1)),static_cast<int>(EvidenceReviewStatus::Accepted));
 expect(!ledger.setReviewStatus(r.evidenceId,EvidenceReviewStatus::Accepted,{}));root.deleteRecursively();
}};
static ResearchEvidenceLedgerTests researchEvidenceLedgerTests;
