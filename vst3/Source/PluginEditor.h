#pragma once

#include "FaceplateControls.h"
#include "FaceplateKnob.h"
#include "FaceplateStyle.h"
#include "LedColumn.h"
#include "PluginProcessor.h"

// The faceplate. Every position below is in pixels at 100% size, relative to the pedal's top-left.
// Nothing here takes keyboard focus, so Reason always receives key presses and releases.
class OutmodednessEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit OutmodednessEditor (OutmodednessProcessor&);
    ~OutmodednessEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int margin = 24; // the window's padding around the pedal
    // The positions in the .cpp are the original layout's, then lifted to take out empty space: everything
    // between the top silkscreen and the footswitches by controlsLift, and the pushbuttons, LEDs
    // and footswitches by footswitchLift, which also comes off the pedal's height.
    static constexpr int controlsLift = 30, footswitchLift = 80;
    static constexpr int pedalWidth = 892, pedalHeight = 866 - footswitchLift;
    static constexpr int knobGrowth = 4; // px added to every knob's size; see addKnob

    void timerCallback() override;
    void paintStaticFaceplate (juce::Graphics&, bool headroom18V);
    float value (const char* id) const;
    void set (const char* id, float denormalised);
    void updateEffectLabels();
    void applyScale (float scale);
    void tapTempo();

    FaceplateKnob& addKnob (const char* paramId, int x, int y, int size, bool onDarkZone,
                            std::function<juce::String (double)> format, double resetValue, const juce::String& label);

    OutmodednessProcessor& pluginProcessor;
    juce::AudioProcessorValueTreeState& state;
    FaceplateLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };

    struct PlacedKnob { std::unique_ptr<FaceplateKnob> knob; int x, y; };
    std::vector<PlacedKnob> knobs;
    FaceplateKnob* engineAParam1 = nullptr;
    FaceplateKnob* engineAParam2 = nullptr;
    FaceplateKnob* engineBParam1 = nullptr;
    FaceplateKnob* engineBParam2 = nullptr;

    ChoiceChip routingChip, engineADynTargetChip, stereoModeChip, engineBDynTargetChip, clockSpeedChip, dawSyncChip;
    SlideSwitch dynamicsModeSwitch, sidechainSwitch;
    RoundPushButton stepEngineA, stepEngineB, stepWave;
    ModulationLed modulationLedLeft, modulationLedRight;
    FootSwitch engineAStomp { FootSwitch::Ring::black }, engineBStomp { FootSwitch::Ring::mint },
               dynamicsStomp { FootSwitch::Ring::lilac }, tapStomp { FootSwitch::Ring::dual };
    LedColumn ledColumn;
    juce::ComboBox scaleMenu; // 150% … 50%; stays full size whatever the scale

    bool limiterLedOn = false, clipLedOn = false; // the yellow and red LEDs by INPUT
    juce::Image staticFaceplate;
    float staticFaceplateScale = 0.0f;
    bool staticFaceplateHeadroom = true;
    std::vector<double> tapTimes;   // ms, the taps of the last 2.4 s
    double tapFlashUntil = 0.0;     // ms; the tap LED flashes for 90 ms
    double beatAnchorMs = 0.0;      // the last tap, so the tempo blinks line up with the taps

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutmodednessEditor)
};
