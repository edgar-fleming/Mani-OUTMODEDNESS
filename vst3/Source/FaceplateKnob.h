#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// A faceplate knob: silkscreen label above, fluted knob, value readout below.
// Drag up/down, double-click to reset.
class FaceplateKnob : public juce::Component
{
public:
    static constexpr int labelHeight = 18; // 16px label row + 2px gap, above the knob

    FaceplateKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, int knobSize, bool onDarkZone,
                   std::function<juce::String (double)> formatValue, double resetValue);

    // The label can change with the selected effect, e.g. "1 · DECAY" / "1 · TIME".
    void setLabel (const juce::String&);
    // The mod depth knob shows a small sine wave before its label.
    void setShowsWaveIcon (bool);

    // Where the knob itself goes, given the top-left of the knob (not the label).
    void placeKnobAt (int x, int y);
    // The knob itself (not the label or readout), in the parent's coordinates.
    juce::Rectangle<int> getKnobBoundsInParent() const { return slider.getBounds() + getPosition(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Slider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    int knobSize;
    bool onDarkZone, showsWaveIcon = false;
    juce::String label;
    std::function<juce::String (double)> formatValue;
};
