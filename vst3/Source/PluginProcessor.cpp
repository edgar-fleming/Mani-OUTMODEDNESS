#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
// Engine B clock speed choices "0.5x", "1x", "2x" as multipliers.
const float clockSpeeds[] = { 0.5f, 1.0f, 2.0f };

// Every parameter. Don't change the IDs or choice strings: saved sessions find their values by them.
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    using Bool = juce::AudioParameterBool;
    using Choice = juce::AudioParameterChoice;
    using juce::ParameterID;
    using juce::StringArray;

    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto addFloat = [&] (const char* id, const char* name, float min, float max, float def)
    {
        p.push_back (std::make_unique<Float> (ParameterID { id, 1 }, name, juce::NormalisableRange<float> (min, max), def));
    };
    auto addBool = [&] (const char* id, const char* name, bool def)
    {
        p.push_back (std::make_unique<Bool> (ParameterID { id, 1 }, name, def));
    };
    auto addChoice = [&] (const char* id, const char* name, StringArray choices, int def)
    {
        p.push_back (std::make_unique<Choice> (ParameterID { id, 1 }, name, choices, def));
    };

    addFloat ("inputGain", "Input", 0.2f, 2.2f, 1.0f);
    addFloat ("outputGain", "Output", 0.0f, 1.8f, 1.0f);
    addChoice ("routing", "Routing", { "series_ab", "series_ba", "parallel" }, 0);
    addChoice ("meterMode", "Meter Mode", { "input", "off", "gr" }, 1);

    addBool ("engineABypassed", "A Bypass", false);
    addChoice ("engineAEffect", "A Effect", { "hall_reverb", "shimmer_verb", "bbd_chorus", "tape_delay",
                                              "lofi_crunch", "comb_resonator", "spectral_freeze", "spring_tank" }, 0);
    addFloat ("engineAParam1", "A Param 1", 0.0f, 1.0f, 0.78f);
    addFloat ("engineAParam2", "A Param 2", 0.0f, 1.0f, 0.36f);
    addFloat ("engineAMix", "A Mix", 0.0f, 1.0f, 0.62f);
    addFloat ("engineADynAmount", "A Dynamic", -1.0f, 1.0f, 0.18f);
    addChoice ("engineADynTarget", "A Dynamic Target", { "clock", "decay", "tone", "mix" }, 0);

    addBool ("engineBBypassed", "B Bypass", false);
    addChoice ("engineBEffect", "B Effect", { "dual_delay", "granular_cloud", "phaser_matrix", "flanger_jet",
                                              "clock_crush", "freq_shifter", "formant_filter", "reverse_echo" }, 0);
    addFloat ("engineBParam1", "B Param 1", 0.0f, 1.0f, 0.42f);
    addFloat ("engineBParam2", "B Param 2", 0.0f, 1.0f, 0.48f);
    addFloat ("engineBMix", "B Mix", 0.0f, 1.0f, 0.45f);
    addChoice ("engineBClockSpeed", "B Clock Speed", { "0.5x", "1x", "2x" }, 1);
    addBool ("engineBModEnabled", "B Mod On", true);
    addChoice ("engineBModShape", "B Mod Shape", { "sine", "triangle", "square", "pulse",
                                                   "ramp_up", "ramp_down", "chaos", "envelope" }, 0);
    addChoice ("engineBStereoMode", "B Stereo Mode", { "linked", "inverted", "offset_lr" }, 1);
    addFloat ("engineBModRate", "B Mod Rate", 0.0f, 1.0f, 0.30f);
    addFloat ("engineBModDepth", "B Mod Depth", 0.0f, 1.0f, 0.36f);
    addFloat ("engineBDynAmount", "B Dynamic", -1.0f, 1.0f, 0.0f);
    addChoice ("engineBDynTarget", "B Dynamic Target", { "mod_depth", "clock_rate", "feedback", "mix" }, 0);

    addBool ("dynamicsBypassed", "Dynamics Bypass", false);
    addChoice ("dynamicsMode", "Dynamics Mode", { "compressor", "expander" }, 0);
    addFloat ("dynamicsThreshold", "Threshold", -48.0f, 0.0f, -18.0f);
    addFloat ("dynamicsAttack", "Attack", 0.001f, 0.15f, 0.012f);
    addFloat ("dynamicsRelease", "Release", 0.02f, 0.9f, 0.22f);
    addFloat ("dynamicsRatio", "Ratio", 1.0f, 20.0f, 4.5f);
    addFloat ("dynamicsMakeup", "Gain", 0.0f, 20.0f, 4.0f);
    addChoice ("sidechainSource", "Sidechain", { "internal", "drum_groove" }, 0);
    addFloat ("sidechainSens", "Ext SC", 0.0f, 1.0f, 0.70f);
    addFloat ("bpm", "BPM", 40.0f, 220.0f, 110.0f);

    // Not on the faceplate; DAW automation only.
    addFloat ("drive", "Drive", 0.0f, 1.0f, 0.26f);
    addBool ("headroom18V", "18V Headroom", true);
    addChoice ("dynamicsPlacement", "Dynamics Placement", { "pre", "post" }, 1);
    addFloat ("engineABaseClock", "A Base Clock", 0.25f, 1.5f, 1.0f);
    addFloat ("engineAPortamento", "A Portamento", 0.0f, 1.0f, 0.28f);
    addBool ("engineAFreezeLatch", "A Freeze Latch", false);
    addBool ("midiClockSync", "Host Tempo Sync", false);

    return { p.begin(), p.end() };
}
} // namespace

OutmodednessProcessor::OutmodednessProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      parameters (*this, nullptr, "OUTMODEDNESS", createParameterLayout())
{
}

void OutmodednessProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    inputStage.prepare (sampleRate);
    engineA.prepare (sampleRate);
    engineB.prepare (sampleRate);
    dynamics.prepare (sampleRate);

    sidechainBuffer.setSize (2, samplesPerBlock);
    parallelBuffer.setSize (2, samplesPerBlock);
    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (param ("outputGain"));
}

bool OutmodednessProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo()
        || layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    const auto sidechain = layouts.getChannelSet (true, 1);
    return sidechain.isDisabled() || sidechain == juce::AudioChannelSet::stereo();
}

void OutmodednessProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();

    if (sidechainBuffer.getNumSamples() == 0) // prepareToPlay hasn't run yet
        return;

    // MIDI note-on reclocks Engine A: C4 (60) is 1x, each semitone away is a factor of 2^(1/12).
    // Pitch bend moves it further, +/-2 semitones (the usual keyboard default).
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (message.isNoteOn())
            lastNote = message.getNoteNumber();
        else if (message.isPitchWheel())
            pitchBendSemitones = 2.0 * (message.getPitchWheelValue() - 8192) / 8192.0;
        else
            continue;
        engineA.setNoteRatioTarget (std::pow (2.0, ((double) (lastNote - 60) + pitchBendSemitones) / 12.0));
    }

    auto bpm = param ("bpm");
    if (flag ("midiClockSync"))
        if (auto* playHead = getPlayHead())
            if (const auto position = playHead->getPosition())
                if (const auto hostBpm = position->getBpm())
                    bpm = juce::jlimit (40.0f, 220.0f, (float) *hostBpm);

    routing = choice ("routing");
    dynamicsPre = choice ("dynamicsPlacement") == 0;
    sidechainExternal = choice ("sidechainSource") == 1;

    inputParams = { param ("inputGain"), param ("drive"), flag ("headroom18V") };

    engineAParams = { flag ("engineABypassed"), choice ("engineAEffect"),
                      param ("engineAParam1"), param ("engineAParam2"), param ("engineAMix"),
                      param ("engineABaseClock"), param ("engineAPortamento"),
                      param ("engineADynAmount"), choice ("engineADynTarget"), flag ("engineAFreezeLatch"), bpm };
    tempoInUse.store (bpm);

    engineBParams = { flag ("engineBBypassed"), choice ("engineBEffect"),
                      param ("engineBParam1"), param ("engineBParam2"), param ("engineBMix"),
                      clockSpeeds[choice ("engineBClockSpeed")], choice ("engineBModShape"), choice ("engineBStereoMode"),
                      param ("engineBModRate"), flag ("engineBModEnabled") ? param ("engineBModDepth") : 0.0f,
                      param ("engineBDynAmount"), choice ("engineBDynTarget"), bpm };

    dynamicsParams = { flag ("dynamicsBypassed"), choice ("dynamicsMode") == 1,
                       param ("dynamicsThreshold"), param ("dynamicsRatio"), param ("dynamicsAttack"),
                       param ("dynamicsRelease"), param ("dynamicsMakeup"), param ("sidechainSens") };

    outputGain.setTargetValue (param ("outputGain"));

    // The DAW's "Sidechain" input, when it is switched on.
    const float* extScL = nullptr;
    const float* extScR = nullptr;
    if (auto* sidechainBus = getBus (true, 1); sidechainBus != nullptr && sidechainBus->isEnabled())
    {
        const auto scBuffer = getBusBuffer (buffer, true, 1);
        if (scBuffer.getNumChannels() >= 2)
        {
            extScL = scBuffer.getReadPointer (0);
            extScR = scBuffer.getReadPointer (1);
        }
    }

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);

    // The scratch buffers are sized for the host's block size; work in chunks in case a host sends more.
    for (int start = 0; start < numSamples;)
    {
        const auto n = std::min (numSamples - start, sidechainBuffer.getNumSamples());
        processChunk (l + start, r + start,
                      extScL != nullptr ? extScL + start : nullptr,
                      extScR != nullptr ? extScR + start : nullptr, n);
        start += n;
    }

    meterInL.store (std::max (meterInL.load(), (float) inputStage.peakL));
    meterInR.store (std::max (meterInR.load(), (float) inputStage.peakR));
    if (inputStage.limiting)
        meterLimiting.store (true);
    if (inputStage.clipped)
        meterClipped.store (true);
    meterGrDb.store (std::min (meterGrDb.load(), (float) dynamics.grDb));
    meterModL.store ((float) engineB.lastModL);
    meterModR.store ((float) engineB.lastModR);
}

void OutmodednessProcessor::processChunk (float* l, float* r, const float* extScL, const float* extScR, int numSamples)
{
    inputStage.process (l, r, numSamples, inputParams);

    // INT: the engines and dynamics follow the signal after the input stage.
    // EXT: they follow the DAW's sidechain input, or the main signal if it isn't connected.
    auto* scL = sidechainBuffer.getWritePointer (0);
    auto* scR = sidechainBuffer.getWritePointer (1);
    const auto useExternal = sidechainExternal && extScL != nullptr;
    juce::FloatVectorOperations::copy (scL, useExternal ? extScL : l, numSamples);
    juce::FloatVectorOperations::copy (scR, useExternal ? extScR : r, numSamples);

    if (dynamicsPre)
        dynamics.process (l, r, scL, scR, numSamples, dynamicsParams);

    runEngines (l, r, scL, numSamples);

    if (! dynamicsPre)
        dynamics.process (l, r, scL, scR, numSamples, dynamicsParams);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = outputGain.getNextValue();
        l[i] *= g;
        r[i] *= g;
    }
}

void OutmodednessProcessor::runEngines (float* l, float* r, const float* sidechain, int numSamples)
{
    if (routing == seriesAB)
    {
        engineA.process (l, r, sidechain, numSamples, engineAParams);
        engineB.process (l, r, sidechain, numSamples, engineBParams);
    }
    else if (routing == seriesBA)
    {
        engineB.process (l, r, sidechain, numSamples, engineBParams);
        engineA.process (l, r, sidechain, numSamples, engineAParams);
    }
    else // parallel: (A + B) * 0.65
    {
        auto* bL = parallelBuffer.getWritePointer (0);
        auto* bR = parallelBuffer.getWritePointer (1);
        juce::FloatVectorOperations::copy (bL, l, numSamples);
        juce::FloatVectorOperations::copy (bR, r, numSamples);

        engineA.process (l, r, sidechain, numSamples, engineAParams);
        engineB.process (bL, bR, sidechain, numSamples, engineBParams);

        juce::FloatVectorOperations::add (l, bL, numSamples);
        juce::FloatVectorOperations::add (r, bR, numSamples);
        juce::FloatVectorOperations::multiply (l, 0.65f, numSamples);
        juce::FloatVectorOperations::multiply (r, 0.65f, numSamples);
    }
}

//==============================================================================
void OutmodednessProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = parameters.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void OutmodednessProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (parameters.state.getType()))
            parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessorEditor* OutmodednessProcessor::createEditor()
{
    return new OutmodednessEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OutmodednessProcessor();
}
