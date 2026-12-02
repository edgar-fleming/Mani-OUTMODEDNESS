#include "FaceplateStyle.h"
#include "BinaryData.h"

namespace Faceplate
{
static juce::Font fontFrom (const juce::Typeface::Ptr& typeface, float height)
{
    return juce::Font (juce::FontOptions (typeface).withHeight (height));
}

juce::Font sansBold (float height)
{
    static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::DMSansBold_ttf, BinaryData::DMSansBold_ttfSize);
    return fontFrom (t, height);
}

juce::Font mono (float height)
{
    static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
    return fontFrom (t, height);
}

juce::Font monoSemiBold (float height)
{
    static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    return fontFrom (t, height);
}

juce::Font monoBold (float height)
{
    static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoBold_ttf, BinaryData::IBMPlexMonoBold_ttfSize);
    return fontFrom (t, height);
}

void drawGlow (juce::Graphics& g, juce::Rectangle<float> led, juce::Colour colour, float radius)
{
    // A radial fade from the LED's edge outwards: much cheaper than a blurred shadow.
    const auto centre = led.getCentre();
    const auto ledRadius = led.getWidth() * 0.5f;
    const auto outer = ledRadius + radius;
    juce::ColourGradient glow (colour, centre.x, centre.y, colour.withAlpha (0.0f), centre.x + outer, centre.y, true);
    glow.addColour (ledRadius / outer, colour.withMultipliedAlpha (0.8f));
    g.setGradientFill (glow);
    g.fillEllipse (centre.x - outer, centre.y - outer, outer * 2.0f, outer * 2.0f);
}
} // namespace Faceplate

void FaceplateLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
{
    const auto size = (float) juce::jmin (width, height);
    const auto cx = (float) x + (float) width * 0.5f;
    const auto cy = (float) y + (float) height * 0.5f;
    const auto tickRadius = size * 0.5f - 2.0f;
    const auto knobRadius = knobBodyRadius (size);
    const auto dark = (bool) slider.getProperties()[onDarkZone];

    // 11 silkscreen scale dots from -135 to +135 degrees
    g.setColour (juce::Colour (dark ? 0xffe4e7eb : 0xff181a1f).withAlpha (0.85f));
    for (int i = 0; i < 11; ++i)
    {
        const auto a = juce::degreesToRadians (-135.0f + (float) i * 27.0f);
        g.fillEllipse (cx + tickRadius * std::sin (a) - 1.35f, cy - tickRadius * std::cos (a) - 1.35f, 2.7f, 2.7f);
    }

    // The knob's shadow is drawn by the editor into the cached faceplate (see drawCastShadow).

    // Six-flute knob body
    juce::Path flutes;
    const auto rOuter = knobRadius, rInner = knobRadius - 3.2f;
    for (int i = 0; i <= 60; ++i)
    {
        const auto theta = (float) i / 60.0f * juce::MathConstants<float>::twoPi;
        const auto flute = std::pow (std::cos (theta * 6.0f), 2.0f);
        const auto r = rInner + (rOuter - rInner) * (0.35f + 0.65f * flute);
        const juce::Point<float> p (cx + r * std::cos (theta), cy + r * std::sin (theta));
        if (i == 0) flutes.startNewSubPath (p);
        else        flutes.lineTo (p);
    }
    flutes.closeSubPath();

    const auto rotation = juce::AffineTransform::rotation (startAngle + sliderPos * (endAngle - startAngle), cx, cy);

    g.setColour (Faceplate::charcoal);
    g.fillPath (flutes, rotation);
    g.setColour (juce::Colour (0xff090a0c));
    g.strokePath (flutes, juce::PathStrokeType (1.0f), rotation);

    const auto capR = knobRadius - 5.0f;
    g.setColour (juce::Colour (0xff1e2127));
    g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colour (0xff2c3038));
    g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.75f);

    // Pointer line, amber while dragging
    juce::Path pointer;
    pointer.startNewSubPath (cx, cy - 2.0f);
    pointer.lineTo (cx, cy - knobRadius + 2.5f);
    g.setColour (slider.isMouseButtonDown() ? juce::Colour (0xfff59e0b) : juce::Colour (0xfff8fafc));
    g.strokePath (pointer, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), rotation);
}
