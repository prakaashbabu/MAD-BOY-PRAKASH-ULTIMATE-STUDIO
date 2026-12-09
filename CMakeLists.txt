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

file(GLOB_RECURSE MBP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp")
target_sources(MadBoyPrakash PRIVATE ${MBP_SOURCES})
target_include_directories(MadBoyPrakash PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")

target_compile_definitions(MadBoyPrakash PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    MBP_VERSION="${PROJECT_VERSION}")

target_link_libraries(MadBoyPrakash PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_gui_extra
    juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

# The project headers include <JuceHeader.h>. JUCE 8 does not create this
# umbrella header automatically, so generate it explicitly for the plugin.
juce_generate_juce_header(MadBoyPrakash)

if(MBP_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(MBP_CoreTests PRODUCT_NAME "MBP Core Tests")
    file(GLOB_RECURSE MBP_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*.cpp")
    target_sources(MBP_CoreTests PRIVATE ${MBP_TEST_SOURCES}
        Source/Core/ModuleRegistry.cpp
        Source/Core/ConfigService.cpp
        Source/Core/Logger.cpp
        Source/Modules/StepMidiGenerator.cpp
        Source/Modules/MultiTrackArrangement.cpp
        Source/Office/OfficeDirectory.cpp
        Source/Office/OfficeMessageBus.cpp
        Source/Office/OfficeCore.cpp
        Source/Office/Boss2IntelligentCore.cpp
        Source/Office/Future/OfficeWorker.cpp
        Source/Office/Future/Boss1ComposerEngine.cpp
        Source/Office/Future/Boss3ResearchEngine.cpp
        Source/Office/Future/ChamberAssistantService.cpp
        Source/Office/Future/OfficeCoordinator.cpp
        Source/Office/Future/OfficePersistenceStore.cpp
        Source/Office/Future/OfficeRuntime.cpp)
    target_include_directories(MBP_CoreTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
    target_link_libraries(MBP_CoreTests PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_audio_basics
        juce::juce_data_structures)
    # Core test sources include project headers that depend on JuceHeader.h too.
    juce_generate_juce_header(MBP_CoreTests)
    add_test(NAME MBP_CoreTests COMMAND MBP_CoreTests)
endif()
