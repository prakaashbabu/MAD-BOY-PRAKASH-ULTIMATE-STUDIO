#include "Boss2OdishaFolkKnowledge.h"

namespace mbp::office::music {

const std::vector<FolkInstrumentKnowledge>& sambalpurInstrumentKnowledge() {
    // Source records identify instruments and broad contexts; they do not provide
    // note-accurate samples, exact bols, tuning, or universal performance patterns.
    static const std::vector<FolkInstrumentKnowledge> data {
        {"sambalpur_dhol", "Dhol", "double-headed percussion",
         "Used broadly in Sambalpuri folk songs and dance accompaniment.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_madal", "Madal", "clay-bodied percussion",
         "The district cultural record describes it as a slower-rhythm drum, often accompanying non-dance songs.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_nishan", "Nishan", "large metal percussion",
         "Documented in worship contexts associated with Kali or Durga and historical battlefield use.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_tasa", "Tasa", "percussion",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_pakhawaj", "Pakhawaj", "barrel percussion",
         "Listed in the Sambalpur regional folk-instrument inventory; local playing grammar requires field verification.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_bansi", "Bansi", "bamboo flute",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_bir_kahali", "Bir-Kahali", "wind instrument",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_gini", "Gini", "small cymbal percussion",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_ektara", "Ektara", "plucked string",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_muhuri", "Muhuri", "double-reed wind",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_ghunguru", "Ghunguru", "ankle bells",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_jhanj", "Jhanj", "cymbal percussion",
         "Listed among folk instruments in the Sambalpur regional instrument inventory.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"sambalpur_timkidi", "Timkidi", "percussion",
         "Included in Sambalpuri Panchabadya instrument teaching material.",
         EvidenceLevel::UniversityCurriculum, "Sambalpur University MPA Sambalpuri Dance syllabus 2024-25"}
    };
    return data;
}

const std::vector<FolkFormKnowledge>& sambalpurDanceAndSongKnowledge() {
    static const std::vector<FolkFormKnowledge> data {
        {"dalkhai", "Dalkhai", "Western Odisha",
         "The Sambalpur district record associates it with festive occasions including Dussehra and Bhaijuntia; songs accompany group dance.",
         "The district record describes performances by young women of Binjhal, Soura and Mirdha communities. Do not generalize this description to every present-day stage performance.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"karma", "Karma", "Western Odisha",
         "A community dance associated in the district record with worship of Karam Sain and group singing/drumming.",
         "The record describes dancers entering in rows with drummers and singers accompanying rhythmic steps.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"humo_bauli", "Humo and Bauli", "Sambalpur region",
         "Described as playful group dances performed by young unmarried girls on special occasions.",
         "The district record characterizes their steps and movements as slow; no fixed BPM or tala is asserted.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"koisabadi", "Koisabadi", "Sambalpur region",
         "The district record associates the form with Gond and Bhuyan communities.",
         "Male dancers are described as holding short sticks; songs are associated with Radha-Krishna narratives.",
         EvidenceLevel::GovernmentCulturalRecord, "Sambalpur District Culture & Heritage"},
        {"dulduli", "Dulduli / Ganda Baja stage form", "Western Odisha",
         "A NCERT Kala Utsav textual summary describes the inter-village orchestra's urban stage transformation as Dulduli.",
         "Seven named rhythmic forms are listed in that summary: Bharni, Parghen, Debta, Jhulen, Dalkhai, Rasarkeli and Ghumura. Treat spellings and local variants as source-specific.",
         EvidenceLevel::ScholarlyStudy, "NCERT Kala Utsav textual summary, Sambalpuri dance section"}
    };
    return data;
}

const std::vector<FolkInstrumentKnowledge>& odissiMusicInstrumentKnowledge() {
    static const std::vector<FolkInstrumentKnowledge> data {
        {"odissi_mardala", "Mardala", "barrel percussion",
         "Identified by Odisha Tourism as a core percussion instrument of Odissi music and dance.",
         EvidenceLevel::GovernmentCulturalRecord, "Odisha Tourism: Classical Dance, Music & Cultural Heritage"}
    };
    return data;
}

bool hasDocumentedEvidence(EvidenceLevel level) noexcept {
    return level != EvidenceLevel::Unverified;
}

} // namespace mbp::office::music
