#pragma once
#include <JuceHeader.h>
#include "ResearchEvidenceLedger.h"

namespace mbp::office
{
class RegionalArtistValidation
{
public:
    // Validates packet structure and verifies every linked source against the local BOSS-3 SHA-256 ledger.
    // Reviewer identity and credentials remain human-supplied and are never independently certified here.
    static bool validatePacket(const juce::var& packet, const ResearchEvidenceLedger& ledger,
                               juce::String& report);
};
}
