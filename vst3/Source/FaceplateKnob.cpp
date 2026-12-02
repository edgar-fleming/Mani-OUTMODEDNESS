#include "FaceplateKnob.h"
#include "FaceplateStyle.h"

namespace
{
constexpr int readoutHeight = 12; // 11px readout text right under the knob, leaving room for the chips below some knobs
constexpr int width = 96;         // one grid column, wide enough for the longest label
}

FaceplateKnob::FaceplateKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, int size, bool dark,
                              std::function<juce::String (double)> format, double resetValue)
    : attachment (state, paramId, slider),
      knobSize (size),
      onDarkZone (dark),
      formatValue (std::move (format))
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (155); // 155px of drag covers the full range
    slider.setDoubleClickReturnValue (true, resetValue);
    slider.getProperties().set (FaceplateLookAndFeel::onDarkZone, dark);
    slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    // Never take keyboard focus, so Reason keeps receiving key presses and releases.
    slider.setWantsKeyboardFocus (false);
    slider.setMouseClickGrabsKeyboardFocus (false);
    slider.onValueChange = [this] { repaint(); };
    slider.onDragStart = [this] { repaint(); };
    slider.onDragEnd = [this] { repaint(); };
    addAndMakeVisible (slider);

    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setSize (width, labelHeight + knobSize + readoutHeight);
}

void FaceplateKnob::setLabel (const juce::String& newLabel)
{
    if (newLabel != label)
    {
        label = newLabel;
        repaint();
    }
}

void FaceplateKnob::setShowsWaveIcon (bool shows)
{
    showsWaveIcon = shows;
    repaint();
}

void FaceplateKnob::placeKnobAt (int x, int y)
{
    setTopLeftPosition (x - (width - knobSize) / 2, y - labelHeight);
}

void FaceplateKnob::resized()
{
    slider.setBounds ((width - knobSize) / 2, labelHeight, knobSize, knobSize);
}

void FaceplateKnob::paint (juce::Graphics& g)
{
    // Label: 12px bold uppercase, tracking 0.06em
    auto labelArea = juce::Rectangle<int> (0, 0, width, 16);
    const auto labelFont = Faceplate::tracked (Faceplate::sansBold (12.0f), 0.06f);
    g.setColour (juce::Colour (onDarkZone ? 0xfff1f3f5 : 0xff15171b));

    if (showsWaveIcon)
    {
        // "∿ DEPTH": a 13px sine glyph, 4px gap, then the label
        const auto text = label.toUpperCase();
        const auto textWidth = juce::GlyphArrangement::getStringWidth (Faceplate::sansBold (13.0f), text);
        const auto total = 10.5f + 4.0f + textWidth;
        const auto left = ((float) width - total) * 0.5f;
        juce::Path wave;
        for (int i = 0; i <= 16; ++i)
        {
            const auto t = (float) i / 16.0f;
            const juce::Point<float> p (left + t * 10.5f, 8.0f - 3.0f * std::sin (t * juce::MathConstants<float>::twoPi));
            if (i == 0) wave.startNewSubPath (p);
            else        wave.lineTo (p);
        }
        g.strokePath (wave, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setFont (Faceplate::tracked (Faceplate::sansBold (13.0f), -0.025f));
        g.drawText (text, juce::Rectangle<float> (left + 14.5f, 0.0f, textWidth + 2.0f, 16.0f), juce::Justification::centredLeft, false);
    }
    else
    {
        g.setFont (labelFont);
        g.drawText (label.toUpperCase(), labelArea, juce::Justification::centred, false);
    }

    // Readout: 11px mono; amber while dragging
    const auto dragging = slider.isMouseButtonDown();
    g.setColour (dragging ? juce::Colour (0xffd97706) : juce::Colour (onDarkZone ? 0xffa8b0bc : 0xff393e47));
    g.setFont (dragging ? Faceplate::monoSemiBold (11.0f) : Faceplate::mono (11.0f));
    g.drawText (formatValue (slider.getValue()),
                juce::Rectangle<int> (0, labelHeight + knobSize, width, 13), juce::Justification::centredTop, false);
}
