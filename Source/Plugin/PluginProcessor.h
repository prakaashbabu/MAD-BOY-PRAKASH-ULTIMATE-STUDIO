#pragma once
#include <JuceHeader.h>
#include "../Core/ModuleRegistry.h"
#include "../Core/ConfigService.h"
#include "../Core/PluginState.h"
#include "../Core/Logger.h"
#include "../Core/ErrorReporter.h"
#include "../Modules/StepMidiGenerator.h"
#include "../Modules/MultiTrackArrangement.h"
#include "../Office/Future/OfficeRuntime.h"
#include "../FI/FITrackOffice.h"

class MadBoyPrakashAudioProcessor final : public juce::AudioProcessor
{
public:
    MadBoyPrakashAudioProcessor();
    ~MadBoyPrakashAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MAD BOY PRAKASH - ULTIMATE STUDIO"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    mbp::ModuleRegistry& getModules() noexcept { return modules; }
    mbp::ConfigService& getConfig() noexcept { return config; }
    void setMidiGeneratorParameters(const mbp::StepMidiGenerator::Parameters& parameters) noexcept;
    mbp::StepMidiGenerator::Parameters getMidiGeneratorParameters() const noexcept;
    mbp::MultiTrackArrangement& getArrangement() noexcept { return arrangement; }
    mbp::fi::FITrackOffice& getFIOffice() noexcept { return *fiOffice; }
    mbp::office::OfficeRuntime& getOfficeRuntime() noexcept { return *officeRuntime; }
    int tickOfficeRuntime();
    bool saveOfficeRuntime();
    int getOfficeTaskCount() const noexcept;
    bool isOfficeRuntimeReady() const noexcept;
    bool setOfficeStorageRoot(const juce::File& root);
    juce::File getOfficeStorageRoot() const;
    bool hasConfiguredOfficeStorageRoot() const;

private:
    mbp::ModuleRegistry modules;
    mbp::ConfigService config;
    mbp::PluginState state;
    mbp::StepMidiGenerator midiGenerator;
    mbp::MultiTrackArrangement arrangement;
    std::unique_ptr<juce::PropertiesFile> userSettings;
    std::unique_ptr<mbp::office::OfficeRuntime> officeRuntime;
    std::unique_ptr<mbp::fi::FITrackOffice> fiOffice;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MadBoyPrakashAudioProcessor)
};
