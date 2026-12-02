#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Small faceplate controls: chips, slide switches, pushbuttons, LEDs and footswitches.
// None of them take keyboard focus, so Reason keeps getting every key press and release.

// Sets a parameter from a faceplate click, as one undoable/automatable gesture.
void setParameterFromFaceplate (juce::AudioProcessorValueTreeState&, const char* id, float denormalisedValue);

// A clickable control. The editor sets onClick; mouse-up inside the control triggers it.
class FaceplateButton : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    FaceplateButton();
    std::function<void()> onClick;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

protected:
    bool pressed = false;
};

// A text chip under a knob, e.g. "A→B" or "→CLOCK". Each click steps to the next choice.
class ChoiceChip : public FaceplateButton
{
public:
    struct Style { juce::Colour background, border, text; };
    ChoiceChip (juce::RangedAudioParameter&, juce::StringArray texts, Style);
    int getIdealWidth() const;
    void paint (juce::Graphics&) override;

private:
    juce::StringArray texts;
    Style style;
    int index = 0;
    juce::ParameterAttachment attachment;
};

// A two-position slide switch with its label underneath, e.g. "COMP / EXP".
class SlideSwitch : public FaceplateButton
{
public:
    SlideSwitch (juce::RangedAudioParameter&, juce::String label);
    void paint (juce::Graphics&) override;

private:
    juce::String label;
    int index = 0;
    juce::ParameterAttachment attachment;
};

// The small round black pushbuttons above the footswitches.
class RoundPushButton : public FaceplateButton
{
public:
    void paint (juce::Graphics&) override;
};

// One of the two LEDs beside the Engine B footswitch. As on the hardware, they show the
// left and right clock modulation: brightness 0..1 follows the modulation as it swings.
class ModulationLed : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    ModulationLed();
    std::function<float()> brightness;
    void paint (juce::Graphics&) override;
};

// A footswitch: colour ring with LED on top, chrome 3PDT switch with hex nut below.
class FootSwitch : public FaceplateButton
{
public:
    enum class Ring { black, mint, lilac, dual };
    static constexpr int width = 56, height = 32 + 28 + 56; // ring, gap, switch

    explicit FootSwitch (Ring);
    // The dress washer under the switch, in the parent's coordinates, for its shadow.
    juce::Rectangle<float> getWasherBoundsInParent() const
    {
        const auto radius = 21.0f * 56.0f / 64.0f; // washer radius 21 in the 64-unit drawing, drawn at 56px
        return juce::Rectangle<float> (radius * 2.0f, radius * 2.0f)
                   .withCentre (getPosition().toFloat() + juce::Point<float> ((float) width * 0.5f, (float) height - 28.0f));
    }
    std::function<bool()> isLit;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override; // only the switch, not the ring, is pressable

private:
    Ring ring;
};
