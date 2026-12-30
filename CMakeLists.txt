cmake_minimum_required(VERSION 3.22)
project(MadBoyPrakashUltimateStudio VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MBP_FETCH_JUCE "Fetch JUCE 8.0.4 when JUCE is not supplied locally" ON)
option(MBP_BUILD_TESTS "Build core unit tests" ON)

if(NOT DEFINED JUCE_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
elseif(MBP_FETCH_JUCE)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
else()
    find_package(JUCE CONFIG REQUIRED)
endif()

# Resolve the JUCE source tree explicitly for the wrapper patch.
if(DEFINED juce_SOURCE_DIR AND EXISTS "${juce_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
    set(MBP_JUCE_SOURCE_DIR "${juce_SOURCE_DIR}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
    set(MBP_JUCE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE")
elseif(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
    set(MBP_JUCE_SOURCE_DIR "${JUCE_DIR}")
elseif(DEFINED JUCE_SOURCE_DIR AND EXISTS "${JUCE_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
    set(MBP_JUCE_SOURCE_DIR "${JUCE_SOURCE_DIR}")
endif()

# Patch only the production VST3 wrapper to expose FI's 20 composition buses plus percussion.
option(MBP_ENABLE_PRODUCTION_VST3_MULTIBUS "Expose FI destinations as separate production VST3 event buses" ON)
if(MBP_ENABLE_PRODUCTION_VST3_MULTIBUS)
    if(NOT TARGET juce::juce_audio_plugin_client)
        message(FATAL_ERROR "MBP multi-bus patch requires the JUCE audio plugin client target")
    endif()
    if(NOT DEFINED MBP_JUCE_SOURCE_DIR)
        message(FATAL_ERROR "MBP multi-bus patch needs the JUCE source tree; use FetchContent or set JUCE_DIR to a source checkout")
    endif()
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/ApplyJuceVST3MultiBusPatch.cmake")
endif()

# Embed the shared curriculum in both the plug-in and test executable so it
# remains available offline after installation.
juce_add_binary_data(MBP_MusicVidyaData SOURCES
    Source/Data/MusicVidya/music_vidya_manifest.json
    Source/Data/MusicVidya/hindi_music_curriculum.json
    Source/Data/MusicVidya/odia_music_curriculum.json
    Source/Data/MusicVidya/sambalpuri_music_curriculum.json
    Source/Data/MusicVidya/learning_system_policy.json)

juce_add_plugin(MadBoyPrakash
    COMPANY_NAME "Mad Boy Prakash"
    BUNDLE_ID "in.madboyprakash.ultimatestudio"
    PLUGIN_MANUFACTURER_CODE MbPk
    PLUGIN_CODE MbU1
    FORMATS VST3 Standalone
    PRODUCT_NAME "MAD BOY PRAKASH - ULTIMATE STUDIO"
    DESCRIPTION "Modular music composition instrument"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

file(GLOB_RECURSE MBP_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp")
target_sources(MadBoyPrakash PRIVATE ${MBP_SOURCES})
target_include_directories(MadBoyPrakash PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_compile_definitions(MadBoyPrakash PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0 MBP_VERSION="${PROJECT_VERSION}")
target_link_libraries(MadBoyPrakash PRIVATE MBP_MusicVidyaData
    juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)
juce_generate_juce_header(MadBoyPrakash)

if(MBP_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(MBP_CoreTests PRODUCT_NAME "MBP Core Tests")
    file(GLOB_RECURSE MBP_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*.cpp")
    # The native Steinberg SDK probe is a separate VST3 target; its entry,
    # processor and controller sources must never be compiled into JUCE tests.
    list(FILTER MBP_TEST_SOURCES EXCLUDE REGEX "/Tests/VST3MultiBusProbe/")
    target_sources(MBP_CoreTests PRIVATE ${MBP_TEST_SOURCES}
        Source/Core/ModuleRegistry.cpp Source/Core/ConfigService.cpp Source/Core/Logger.cpp
        Source/Modules/StepMidiGenerator.cpp Source/Modules/MultiTrackArrangement.cpp
        Source/Office/OfficeDirectory.cpp Source/Office/OfficeMessageBus.cpp Source/Office/OfficeCore.cpp
        Source/Office/Boss2IntelligentCore.cpp Source/Office/Future/OfficeWorker.cpp
        Source/Office/Future/Boss1ComposerEngine.cpp Source/Office/Future/ArrangementComposer.cpp Source/Office/Future/Boss2MusicRuleEngine.cpp
        Source/Office/Future/Boss3ResearchEngine.cpp Source/Office/Future/MusicVidyaKnowledgeBase.cpp
        Source/Office/Future/ChamberAssistantService.cpp Source/Office/Future/OfficeCoordinator.cpp
        Source/Office/Future/OfficePersistenceStore.cpp Source/Office/Future/OfficeRuntime.cpp
        Source/Office/Future/ResearchEvidenceLedger.cpp
        Source/Office/Future/OfflineEvidenceExtractionProvider.cpp
        Source/Office/Future/Boss3InputManager.cpp Source/Office/Future/Boss3Core.cpp
        Source/Office/Future/Boss3ProcessingEngine.cpp Source/Office/Future/Boss3AdvancedMusicIntelligence.cpp
        Source/Office/Future/Boss3IndianClassicalIntelligence.cpp Source/Office/Future/Boss3RegionalMusicIntelligence.cpp
        Source/Office/Future/Boss3DocumentLearningIntelligence.cpp Source/Office/Future/Boss3ModelIntelligenceManager.cpp
        Source/Office/Future/MusicVidyaLearningSystem.cpp Source/Office/Future/OfficeAdvancedServices.cpp
        Source/Office/Future/Boss3EvidenceConfidenceValidator.cpp Source/Office/Future/Boss3MusicKnowledgeMemory.cpp
        Source/Office/Future/RegionalArtistValidation.cpp Source/Office/Future/RegionalRhythmIntelligence.cpp
        Source/FI/FITrackOffice.cpp Source/FI/FIRealtimeEngine.cpp Source/FI/FINoteSnapshot.cpp
        Source/MIDI/PianoRollModel.cpp)
    target_include_directories(MBP_CoreTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
    target_link_libraries(MBP_CoreTests PRIVATE MBP_MusicVidyaData
        juce::juce_cryptography juce::juce_core juce::juce_events juce::juce_audio_basics
        juce::juce_audio_formats juce::juce_data_structures juce::juce_dsp)
    juce_generate_juce_header(MBP_CoreTests)
    add_test(NAME MBP_CoreTests COMMAND MBP_CoreTests)
endif()


# Test-only native VST3 SDK prototype. This is deliberately excluded from the
# release VST3 + Standalone package until its host compatibility is proven.
option(MBP_BUILD_VST3_MULTIBUS_PROBE "Build the isolated Steinberg SDK multi-event-bus probe" OFF)
if(MBP_BUILD_VST3_MULTIBUS_PROBE)
    if(CMAKE_VERSION VERSION_LESS "3.25")
        message(FATAL_ERROR "The pinned Steinberg VST3 SDK 3.8.1 requires CMake 3.25 or newer.")
    endif()

    include(FetchContent)
    set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON CACHE BOOL "" FORCE)
    set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
    set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(MBP_VST3SDK
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96
        GIT_SUBMODULES base cmake pluginterfaces public.sdk
        GIT_SUBMODULES_RECURSE TRUE
        GIT_SHALLOW FALSE)

    FetchContent_GetProperties(MBP_VST3SDK)
    if(NOT mbp_vst3sdk_POPULATED)
        FetchContent_Populate(MBP_VST3SDK)
        add_subdirectory(${mbp_vst3sdk_SOURCE_DIR} ${mbp_vst3sdk_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()

    smtg_enable_vst3_sdk()
    add_subdirectory(Tests/VST3MultiBusProbe)
endif()
