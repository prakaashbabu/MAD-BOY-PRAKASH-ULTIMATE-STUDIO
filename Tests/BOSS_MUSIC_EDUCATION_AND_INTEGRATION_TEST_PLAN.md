# BOSS Music Education and Integration Test Plan

Version: 1.0.0

## Purpose
Verify that BOSS-1, BOSS-2 and BOSS-3 can use the same Hindi, Odia and Sambalpuri Music Vidya datasets, that BOSS-2 reviews work between research and composition, and that music-rule checks remain transparent.

## Existing automated test entry point
`Tests/OfficeMusicIntegrationTests.cpp` already exercises:
- loading three curriculum datasets;
- availability of Hindi, Odia and Sambalpuri language contexts;
- BOSS-3 research task -> BOSS-2 report collection/review -> BOSS-1 composition task;
- BOSS-2 preset creation and melody evaluation.

Run the repository's configured CMake/CTest workflow after building the project. The exact build commands depend on the configured JUCE toolchain and are documented in `Documentation/BUILD_WINDOWS.md`.

## Required test cases
1. **Manifest validity**: JSON parses; every manifest dataset file exists; load order is deterministic.
2. **Dataset isolation**: Hindi, Odia and Sambalpuri content can be queried independently without accidental language substitution.
3. **Shared access**: BOSS-1 and BOSS-3 can read the same loaded dataset; only BOSS-2 is the canonical writer.
4. **Missing data**: absent or invalid dataset produces a diagnostic and is never represented as successfully loaded.
5. **Provenance**: research claims carry source metadata; unsupported tradition claims are marked uncertain.
6. **Office relay**: task IDs/correlation IDs survive delegation, report collection, review and downstream assignment.
7. **Prerequisite gate**: BOSS-1 does not receive a research-dependent task as ready until BOSS-2 approves its prerequisite.
8. **Rule engine**: invalid MIDI note events are flagged; valid events are scored within 0–100; hard failures are not hidden by a soft score.
9. **Regional nuance**: tests do not enforce one fixed instrument lineup, tala or tempo for every Sambalpuri or Odia song.
10. **Regression**: existing CoreTests, OfficeBoss2Tests and OfficeRuntimeTests continue to pass.

## Human review checklist
- Confirm the dialect and regional context with a knowledgeable speaker or performer.
- Check pronunciation, syllable stress and singability with a vocalist.
- Verify instrument names and roles against reliable regional sources or practitioners.
- Listen to the arrangement; a passing MIDI structure test does not prove musical authenticity.
- Record reviewer, date, dataset version and corrections.

## Acceptance criteria
- All existing automated tests pass.
- New tests for the listed edge cases are added to the project test target.
- No test claims real-world listening or cultural validation unless a human review was actually performed.
- Documentation states clearly which integrations are implemented and which remain planned.

## Status
This is a test plan and integration contract. It is not a test execution report. Build and run the suite in the target Windows/JUCE environment to establish pass/fail status.
