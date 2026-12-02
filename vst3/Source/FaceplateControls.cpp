#include "FaceplateControls.h"
#include "FaceplateStyle.h"

void setParameterFromFaceplate (juce::AudioProcessorValueTreeState& state, const char* id, float value)
{
    auto* p = state.getParameter (id);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (value));
    p->endChangeGesture();
}

//==============================================================================
FaceplateButton::FaceplateButton()
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void FaceplateButton::mouseDown (const juce::MouseEvent&)
{
    pressed = true;
    repaint();
}

void FaceplateButton::mouseUp (const juce::MouseEvent& e)
{
    const auto wasPressed = pressed;
    pressed = false;
    repaint();
    if (wasPressed && contains (e.getPosition()) && onClick)
        onClick();
}

//==============================================================================
ChoiceChip::ChoiceChip (juce::RangedAudioParameter& p, juce::StringArray chipTexts, Style chipStyle)
    : texts (std::move (chipTexts)),
      style (chipStyle),
      attachment (p, [this] (float value) { index = juce::roundToInt (value); repaint(); })
{
    attachment.sendInitialUpdate();
    onClick = [this] { attachment.setValueAsCompleteGesture ((float) ((index + 1) % texts.size())); };
}

int ChoiceChip::getIdealWidth() const
{
    auto widest = 0.0f;
    for (const auto& t : texts)
        widest = juce::jmax (widest, juce::GlyphArrangement::getStringWidth (Faceplate::mono (10.0f), t));
    return juce::roundToInt (widest) + 14; // px-1.5 padding and a 1px border each side
}

void ChoiceChip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (style.background);
    g.fillRoundedRectangle (bounds, 2.0f);
    if (! style.border.isTransparent())
    {
        g.setColour (style.border);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 2.0f, 1.0f);
    }
    g.setColour (style.text);
    g.setFont (Faceplate::mono (10.0f));
    g.drawText (texts[index], getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
SlideSwitch::SlideSwitch (juce::RangedAudioParameter& p, juce::String switchLabel)
    : label (std::move (switchLabel)),
      attachment (p, [this] (float value) { index = juce::roundToInt (value); repaint(); })
{
    attachment.sendInitialUpdate();
    onClick = [this] { attachment.setValueAsCompleteGesture ((float) (1 - index)); };
}

void SlideSwitch::paint (juce::Graphics& g)
{
    const juce::Rectangle<float> track ((float) getWidth() * 0.5f - 14.0f, 4.0f, 28.0f, 14.0f);
    g.setColour (juce::Colour (0xff1b1d22));
    g.fillRoundedRectangle (track, 7.0f);
    g.setColour (juce::Colour (0xff0a0b0d));
    g.drawRoundedRectangle (track.reduced (0.5f), 6.5f, 1.0f);

    const juce::Rectangle<float> thumb (track.getX() + 3.0f + (float) index * 11.0f, track.getY() + 2.0f, 12.0f, 10.0f);
    juce::ColourGradient metal (juce::Colour (0xfff1f5f9), 0.0f, thumb.getY(), juce::Colour (0xff646b75), 0.0f, thumb.getBottom(), false);
    metal.addColour (0.5, juce::Colour (0xffa1a8b3));
    g.setGradientFill (metal);
    g.fillRoundedRectangle (thumb, 2.0f);
    g.setColour (juce::Colour (0xff272b32));
    g.drawRoundedRectangle (thumb.reduced (0.5f), 2.0f, 1.0f);

    g.setColour (Faceplate::charcoal);
    g.setFont (Faceplate::tracked (Faceplate::sansBold (10.5f), 0.06f));
    g.drawText (label, juce::Rectangle<int> (0, (int) track.getBottom() + 6, getWidth(), 12), juce::Justification::centredTop, false);
}

//==============================================================================
void RoundPushButton::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f).translated (0.0f, pressed ? 1.0f : 0.0f);
    juce::Path circle;
    circle.addEllipse (b); // its shadow is drawn by the editor into the cached faceplate

    juce::ColourGradient body (juce::Colour (0xff343840), 0.0f, b.getY(), juce::Colour (0xff0e1013), 0.0f, b.getBottom(), false);
    body.addColour (0.5, juce::Colour (0xff1b1d22));
    g.setGradientFill (body);
    g.fillPath (circle);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawEllipse (b.reduced (1.0f).withTrimmedBottom (1.0f), 0.6f);
    g.setColour (juce::Colour (0xff090a0c));
    g.drawEllipse (b, 1.0f);
}

//==============================================================================
ModulationLed::ModulationLed()
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

void ModulationLed::paint (juce::Graphics& g)
{
    const auto dot = getLocalBounds().toFloat().withSizeKeepingCentre (10.0f, 10.0f);
    const auto level = brightness ? juce::jlimit (0.0f, 1.0f, brightness()) : 0.0f;
    if (level > 0.0f)
        Faceplate::drawGlow (g, dot, juce::Colour (0xff22d3ee).withAlpha (0.95f * level), 7.0f);
    g.setColour (juce::Colour (0xff636972).interpolatedWith (juce::Colour (0xff67e8f9), level));
    g.fillEllipse (dot);
    g.setColour (juce::Colour (0xff4e545c));
    g.drawEllipse (dot.reduced (0.5f), 1.0f);
}

//==============================================================================
FootSwitch::FootSwitch (Ring r) : ring (r)
{
    setSize (width, height);
}

void FootSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (e.y >= height - 56)
        FaceplateButton::mouseDown (e);
}

void FootSwitch::paint (juce::Graphics& g)
{
    // --- Colour ring + recessed LED (viewBox 36 drawn at 32px) ---
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::scale (32.0f / 36.0f).translated ((float) (width - 32) * 0.5f, 0.0f));
        auto circle = [&g] (float r, juce::Colour c) { g.setColour (c); g.fillEllipse (18.0f - r, 18.0f - r, r * 2.0f, r * 2.0f); };

        switch (ring)
        {
            case Ring::black: circle (14.0f, Faceplate::charcoal); break;
            case Ring::mint:  circle (14.0f, Faceplate::mint); break;
            case Ring::lilac: circle (14.0f, Faceplate::lilac); break;
            case Ring::dual:
            {
                circle (14.5f, Faceplate::charcoal);
                circle (12.0f, Faceplate::mint);
                juce::Path half; // right half in lilac
                half.startNewSubPath (18.0f, 6.0f);
                half.addCentredArc (18.0f, 18.0f, 12.0f, 12.0f, 0.0f, 0.0f, juce::MathConstants<float>::pi);
                half.closeSubPath();
                g.setColour (Faceplate::lilac);
                g.fillPath (half);
                break;
            }
        }

        circle (7.2f, juce::Colour (0xff959b9e));

        const auto lit = isLit && isLit();
        const auto ledColour = ! lit ? juce::Colour (0xff3e434b)
                             : ring == Ring::mint  ? juce::Colour (0xff5eead4)
                             : ring == Ring::lilac ? juce::Colour (0xfff0abfc)
                             : ring == Ring::dual  ? juce::Colour (0xff67e8f9)
                                                   : juce::Colour (0xfffbbf24);
        const juce::Rectangle<float> led (13.8f, 13.8f, 8.4f, 8.4f);
        if (lit)
            Faceplate::drawGlow (g, led, ledColour, 5.0f);
        g.setColour (ledColour);
        g.fillEllipse (led);
        g.setColour (juce::Colour (0xff595f66));
        g.drawEllipse (led, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillEllipse (15.8f, 15.8f, 2.0f, 2.0f);
    }

    // --- Chrome footswitch with hex nut (viewBox 64 drawn at 56px) ---
    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::scale (56.0f / 64.0f).translated (0.0f, (float) (height - 56)));
    auto circle = [] (float r) { juce::Path p; p.addEllipse (32.0f - r, 32.0f - r, r * 2.0f, r * 2.0f); return p; };

    // The washer's shadow is drawn by the editor into the cached faceplate.
    g.setColour (juce::Colour (0xff7d838c)); // dress washer
    g.fillPath (circle (21.0f));
    g.setColour (juce::Colour (0xff454a52));
    g.strokePath (circle (21.0f), juce::PathStrokeType (1.0f));

    juce::Path hex; // hex nut
    hex.startNewSubPath (32.0f, 12.0f);
    hex.lineTo (49.3f, 22.0f); hex.lineTo (49.3f, 42.0f); hex.lineTo (32.0f, 52.0f);
    hex.lineTo (14.7f, 42.0f); hex.lineTo (14.7f, 22.0f); hex.closeSubPath();
    juce::ColourGradient hexMetal (juce::Colour (0xffe4e7eb), 14.7f, 12.0f, juce::Colour (0xff52575e), 49.3f, 52.0f, false);
    hexMetal.addColour (0.45, juce::Colour (0xff9da3ac));
    g.setGradientFill (hexMetal);
    g.fillPath (hex);
    g.setColour (juce::Colour (0xff3c4148));
    g.strokePath (hex, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));

    g.setColour (juce::Colour (0xff636972)); // threaded bushing collar
    g.fillPath (circle (13.5f));
    g.setColour (juce::Colour (0xff363a40));
    g.strokePath (circle (13.5f), juce::PathStrokeType (1.0f));
    g.setColour (juce::Colour (0xff9097a0));
    g.fillPath (circle (11.5f));
    g.setColour (juce::Colour (0xff4c525a));
    g.strokePath (circle (11.5f), juce::PathStrokeType (0.8f));

    // Plunger cap: the only part that moves when pressed.
    if (pressed)
        g.addTransform (juce::AffineTransform::scale (0.94f, 0.94f, 32.0f, 32.0f));
    juce::ColourGradient plunger (juce::Colour (0xfff8fafc), 32.0f - 9.2f * 0.7f, 32.0f - 9.2f * 0.8f,
                                  juce::Colour (0xff949aa3), 32.0f + 9.2f * 0.7f, 32.0f + 9.2f * 0.8f, false);
    plunger.addColour (0.4, juce::Colour (0xffc4c9d0));
    plunger.addColour (0.85, juce::Colour (0xff6d737b));
    g.setGradientFill (plunger);
    g.fillPath (circle (9.2f));
    g.setColour (juce::Colour (0xff3d4249));
    g.strokePath (circle (9.2f), juce::PathStrokeType (1.0f));
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.strokePath (circle (6.8f), juce::PathStrokeType (0.7f));
}
