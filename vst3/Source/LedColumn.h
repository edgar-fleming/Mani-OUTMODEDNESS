#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// The right-hand 16-LED column: Engine A effect icons
// (rows 1-8), Engine B effect icons (rows 9-16), the wave-shape tab, and the
// INPUT / FX / G.R. meter switch. Positions are relative to the column's top-left.
class LedColumn : public juce::Component
{
public:
    static constexpr int width = 146, height = 492;

    explicit LedColumn (juce::AudioProcessorValueTreeState&);

    // Meter readings, set by the editor at 30 Hz.
    void setMeters (float inputLevel, float grDb);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    float value (const char* id) const;

    juce::AudioProcessorValueTreeState& state;
    float inputLevel = 0.0f, grDb = 0.0f;
    juce::Point<int> pressPosition;
    std::unique_ptr<juce::Drawable> engineAIcons[8][2], engineBIcons[8][2], waveIcons[8][2]; // [icon][selected]
};
