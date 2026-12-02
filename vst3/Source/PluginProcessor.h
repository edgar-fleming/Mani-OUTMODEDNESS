#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DspStages.h"

class OutmodednessProcessor : public juce::AudioProcessor
{
public:
    OutmodednessProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;

    // Written by the audio thread, read and reset by the editor's 30 Hz timer.
    std::atomic<float> meterInL { 0.0f }, meterInR { 0.0f }, meterGrDb { 0.0f };
    std::atomic<bool> meterLimiting { false }, meterClipped { false };
    std::atomic<float> meterModL { 0.0f }, meterModR { 0.0f }; // Engine B clock modulation, -1..1
    std::atomic<float> tempoInUse { 110.0f }; // the BPM knob/tap, or the host's tempo when synced

private:
    void processChunk (float* l, float* r, const float* extScL, const float* extScR, int numSamples);
    void runEngines (float* l, float* r, const float* sidechain, int numSamples);

    float param (const char* id) const { return parameters.getRawParameterValue (id)->load(); }
    bool flag (const char* id) const { return param (id) > 0.5f; }
    int choice (const char* id) const { return (int) param (id); }

    ObsolescenceInputStage inputStage;
    ObsolescenceEngineA engineA;
    ObsolescenceEngineB engineB;
    ObsolescenceDynamics dynamics;

    // Per-block parameter snapshots, filled at the top of processBlock.
    enum Routing { seriesAB, seriesBA, parallel };
    int routing = seriesAB;
    bool dynamicsPre = false;
    bool sidechainExternal = false;
    ObsolescenceInputStage::Params inputParams {};
    ObsolescenceEngineA::Params engineAParams {};
    ObsolescenceEngineB::Params engineBParams {};
    ObsolescenceDynamics::Params dynamicsParams {};

    juce::AudioBuffer<float> sidechainBuffer, parallelBuffer;
    juce::SmoothedValue<float> outputGain;
    int lastNote = 60;                 // the last MIDI note played, for reclocking Engine A
    double pitchBendSemitones = 0.0;   // the pitch wheel's offset on top of it

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutmodednessProcessor)
};
