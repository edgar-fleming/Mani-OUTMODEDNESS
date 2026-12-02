#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Fonts and colours of the faceplate, and the knob drawing.
namespace Faceplate
{
juce::Font sansBold (float height);      // DM Sans Bold       (labels)
juce::Font mono (float height);          // IBM Plex Mono       (readouts, chips)
juce::Font monoSemiBold (float height);  // IBM Plex Mono 600   (top silkscreen)
juce::Font monoBold (float height);      // IBM Plex Mono 700   (LED numbers, wordmarks)

// Text from a UTF-8 literal, for the faceplate's ·, ±, → and × characters.
inline juce::String text (const char* utf8) { return juce::String::fromUTF8 (utf8); }

// CSS letter-spacing in em, as JUCE's kerning factor.
inline juce::Font tracked (juce::Font f, float em) { return f.withExtraKerningFactor (em); }

const juce::Colour charcoal { 0xff17191d };
const juce::Colour mint     { 0xffb8e3d2 };
const juce::Colour lilac    { 0xffdec9e8 };

// A soft coloured glow behind an LED, like CSS box-shadow 0 0 <radius>px <colour>.
void drawGlow (juce::Graphics&, juce::Rectangle<float> led, juce::Colour, float radius);
} // namespace Faceplate

// Draws the fluted knobs.
class FaceplateLookAndFeel : public juce::LookAndFeel_V4
{
public:
    // Set on knobs on the black Engine A zone, which use light scale dots.
    static constexpr const char* onDarkZone = "onDarkZone";

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle, juce::Slider&) override;

    // The knob body's radius for a knob of this size; the editor needs it to draw the knob's shadow.
    static float knobBodyRadius (float knobSize) { return knobSize * 0.5f - 8.0f; }
};
