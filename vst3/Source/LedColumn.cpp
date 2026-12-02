#include "LedColumn.h"
#include "FaceplateControls.h"
#include "FaceplateStyle.h"

namespace
{
// Layout, relative to the column's top-left.
constexpr int rowHeight = 26;
constexpr int matrixX = 10, matrixY = 10, matrixWidth = 90, matrixHeight = 418;
constexpr int iconX = 11, iconWidth = 40, lilacX = 51, lilacWidth = 48, firstRowY = 11;
constexpr int waveX = 104, waveWidth = 32, firstWaveY = 218;
const juce::Rectangle<float> meterBox (11.8f, 438.0f, 122.4f, 23.5f);
const juce::Rectangle<float> meterButtons[] = { { 14.8f, 441.0f, 45.3f, 17.5f },
                                                { 62.1f, 441.0f, 27.7f, 17.5f },
                                                { 91.8f, 441.0f, 39.4f, 17.5f } };
// In the order of the meterMode choices: "input", "off", "gr".
const char* meterLabels[] = { "INPUT", "FX", "G.R." };

// The LED icons as SVG. STROKE/FILL mark outlined and filled shapes; black is swapped for
// the icon colour.
juce::String svg (const char* viewBox, const char* body)
{
    return juce::String ("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"") + viewBox + "\">" + body + "</svg>";
}
#define STROKE(w) "<g fill=\"none\" stroke=\"#000000\" stroke-width=\"" #w "\">"
#define FILL "<g fill=\"#000000\">"

const char* engineASvg[] = {
    STROKE(1.4) "<polygon points=\"9,2 15,5.5 15,12.5 9,16 3,12.5 3,5.5\"/><polyline points=\"3,5.5 9,9 15,5.5\"/><line x1=\"9\" y1=\"9\" x2=\"9\" y2=\"16\"/></g>",
    FILL "<path d=\"M9 2l1.1 2.7L13 5.8l-2.9 1.1L9 9.6 7.9 6.9 5 5.8l2.9-1.1z\"/><path d=\"M4.2 10.5l.6 1.5 1.5.6-1.5.6-.6 1.5-.6-1.5-1.5-.6 1.5-.6z\"/><path d=\"M13.5 10l.7 1.7 1.7.7-1.7.7-.7 1.7-.7-1.7-1.7-.7 1.7-.7z\"/></g>",
    STROKE(1.4) "<circle cx=\"6.5\" cy=\"9\" r=\"3.5\"/><circle cx=\"11.5\" cy=\"9\" r=\"3.5\"/></g>",
    STROKE(1.3) "<rect x=\"2\" y=\"4\" width=\"14\" height=\"10\" rx=\"1.5\"/><circle cx=\"6\" cy=\"9\" r=\"1.8\"/><circle cx=\"12\" cy=\"9\" r=\"1.8\"/><line x1=\"6\" y1=\"11\" x2=\"12\" y2=\"11\"/></g>",
    FILL "<rect x=\"2\" y=\"12\" width=\"2\" height=\"4\"/><rect x=\"5\" y=\"10\" width=\"2\" height=\"6\"/><rect x=\"8\" y=\"8\" width=\"2\" height=\"8\"/><rect x=\"11\" y=\"5\" width=\"2\" height=\"11\"/><rect x=\"14\" y=\"3\" width=\"2\" height=\"13\"/></g>",
    STROKE(1.4) "<path d=\"M2 9c2.5-4 11.5-4 14 0-2.5 4-11.5 4-14 0z\"/><circle cx=\"9\" cy=\"9\" r=\"2\" fill=\"#000000\"/></g>",
    STROKE(1.4) "<path d=\"M2 6q2-2 4 0t4 0 4 0\"/><path d=\"M2 10q2-2 4 0t4 0 4 0\"/><path d=\"M2 14q2-2 4 0t4 0 4 0\"/></g>",
    STROKE(1.4) "<path d=\"M3 9c0-3 3-3 3 0s3 3 3 0 3-3 3 0 3 3 3 0\"/></g>",
};

const char* engineBSvg[] = {
    STROKE(1.4) "<circle cx=\"5.5\" cy=\"9\" r=\"3.2\"/><circle cx=\"12.5\" cy=\"9\" r=\"3.2\"/><circle cx=\"5.5\" cy=\"9\" r=\"0.8\" fill=\"#000000\"/><circle cx=\"12.5\" cy=\"9\" r=\"0.8\" fill=\"#000000\"/></g>",
    STROKE(1.4) "<polygon points=\"9,2.5 14.5,5.5 14.5,12.5 9,15.5 3.5,12.5 3.5,5.5\"/><circle cx=\"7\" cy=\"8\" r=\"0.8\" fill=\"#000000\"/><circle cx=\"11\" cy=\"10\" r=\"0.8\" fill=\"#000000\"/></g>",
    STROKE(1.5) "<polyline points=\"2,12 7,6 10,11 16,5\"/></g>",
    FILL "<path d=\"M2 13V5l4 4 4-4v8z\"/><rect x=\"12\" y=\"5\" width=\"4\" height=\"8\"/></g>",
    FILL "<rect x=\"2\" y=\"5\" width=\"2\" height=\"8\"/><rect x=\"5\" y=\"3\" width=\"2\" height=\"5\"/><rect x=\"8\" y=\"9\" width=\"2\" height=\"6\"/><rect x=\"11\" y=\"4\" width=\"2\" height=\"9\"/><rect x=\"14\" y=\"7\" width=\"2\" height=\"6\"/></g>",
    STROKE(1.3) "<rect x=\"2.5\" y=\"5\" width=\"13\" height=\"8\" rx=\"1\"/><circle cx=\"6\" cy=\"9\" r=\"1\" fill=\"#000000\"/><circle cx=\"9\" cy=\"9\" r=\"1\" fill=\"#000000\"/><circle cx=\"12\" cy=\"9\" r=\"1\" fill=\"#000000\"/></g>",
    STROKE(1.4) "<path d=\"M2 13c2-7 5-7 7 0 2-5 5-5 7 0\"/></g>",
    FILL "<polygon points=\"15,4 15,14 3,14\"/></g>",
};

const char* waveSvg[] = {
    "<path d=\"M1 6c2-5 4-5 6 0s4 5 6 0 3-4 4 0\"/>",
    "<polyline points=\"1,9 5,2 9,9 13,2 17,9\"/>",
    "<polyline points=\"1,9 1,3 6,3 6,9 11,9 11,3 16,3 16,9\"/>",
    "<polyline points=\"1,8 4,8 4,3 8,3 8,10 12,10 12,4 16,4\"/>",
    "<polyline points=\"1,9 6,2 6,9 11,2 11,9 16,2 16,9\"/>",
    "<polyline points=\"1,2 6,9 6,2 11,9 11,2 16,9\"/>",
    "<polyline points=\"1,6 3,2 6,10 9,4 12,9 15,2 17,6\"/>",
    "<path d=\"M1 10Q5 1 9 10t8 0\"/>",
};
#undef STROKE
#undef FILL

std::unique_ptr<juce::Drawable> makeIcon (const juce::String& svgText, juce::Colour colour)
{
    auto xml = juce::parseXML (svgText);
    jassert (xml != nullptr);
    auto icon = juce::Drawable::createFromSVG (*xml);
    icon->replaceColour (juce::Colours::black, colour);
    return icon;
}

juce::Rectangle<float> rowArea (int x, int width, int row, int firstY)
{
    return { (float) x, (float) (firstY + row * rowHeight), (float) width, (float) rowHeight };
}
} // namespace

LedColumn::LedColumn (juce::AudioProcessorValueTreeState& s) : state (s)
{
    // Each icon in its normal [0] and selected [1] colour, made once.
    for (int i = 0; i < 8; ++i)
    {
        const auto wave = svg ("0 0 18 12", (juce::String ("<g fill=\"none\" stroke=\"#000000\" stroke-width=\"1.4\">") + waveSvg[i] + "</g>").toRawUTF8());
        engineAIcons[i][0] = makeIcon (svg ("0 0 18 18", engineASvg[i]), juce::Colour (0xffd8dce2));
        engineAIcons[i][1] = makeIcon (svg ("0 0 18 18", engineASvg[i]), juce::Colour (0xfffcd34d));
        engineBIcons[i][0] = makeIcon (svg ("0 0 18 18", engineBSvg[i]), juce::Colour (0xff15181c));
        engineBIcons[i][1] = makeIcon (svg ("0 0 18 18", engineBSvg[i]), juce::Colour (0xff0b1410));
        waveIcons[i][0] = makeIcon (wave, juce::Colour (0xffcbd2dc));
        waveIcons[i][1] = makeIcon (wave, juce::Colour (0xff67e8f9));
    }
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setSize (width, height);
}

float LedColumn::value (const char* id) const
{
    return state.getRawParameterValue (id)->load();
}

void LedColumn::setMeters (float newInputLevel, float newGrDb)
{
    inputLevel = newInputLevel;
    grDb = newGrDb;
    repaint();
}

void LedColumn::paint (juce::Graphics& g)
{
    const auto engineABypassed = value ("engineABypassed") > 0.5f;
    const auto engineBBypassed = value ("engineBBypassed") > 0.5f;
    const auto modEnabled = value ("engineBModEnabled") > 0.5f;
    const auto effectA = (int) value ("engineAEffect");
    const auto effectB = (int) value ("engineBEffect");
    const auto modShape = (int) value ("engineBModShape");
    const auto meterMode = (int) value ("meterMode"); // 0 input, 1 off (FX), 2 gr

    // Input level to 1..16 LEDs (bottom-up), gain reduction 0..-24 dB to 1..16 (top-down)
    const auto inDb = 20.0f * std::log10 (std::max (inputLevel, 1.0e-4f));
    const auto inSegs = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (inDb + 42.0f) / 42.0f) * 16.0f);
    const auto grSegs = std::min (16, juce::roundToInt (std::abs (grDb) / 24.0f * 16.0f));

    // Black housing: p-2, rounded 28, 2px border
    const auto outer = getLocalBounds().toFloat();
    g.setColour (Faceplate::charcoal);
    g.fillRoundedRectangle (outer, 28.0f);
    g.setColour (juce::Colour (0xff121417));
    g.drawRoundedRectangle (outer.reduced (1.0f), 27.0f, 2.0f);

    // 16-row matrix, clipped to its rounded corners
    const juce::Rectangle<float> matrix ((float) matrixX, (float) matrixY, (float) matrixWidth, (float) matrixHeight);
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (matrix, 20.0f);
        g.reduceClipRegion (clip);

        for (int row = 0; row < 16; ++row)
        {
            const auto isA = row < 8;
            const auto idx = isA ? row : row - 8;
            const auto selected = isA ? (! engineABypassed && idx == effectA) : (! engineBBypassed && idx == effectB);

            // Icon cell
            const auto icon = rowArea (iconX, iconWidth, row, firstRowY);
            const auto cellColour = isA ? (selected ? juce::Colour (0xff2c313a) : Faceplate::charcoal)
                                        : (selected ? juce::Colour (0xff8fd2ba) : Faceplate::mint);
            g.setColour (cellColour);
            g.fillRect (icon);
            if (! isA && selected)
            {
                g.setColour (Faceplate::charcoal.withAlpha (0.4f));
                g.drawRect (icon, 1.0f);
            }
            (isA ? engineAIcons : engineBIcons)[idx][selected ? 1 : 0]->drawWithin (g, icon.withSizeKeepingCentre (16.0f, 16.0f),
                                                                                      juce::RectanglePlacement::centred, 1.0f);

            // Lilac LED cell with its 1px left border
            const auto cell = rowArea (lilacX, lilacWidth, row, firstRowY);
            g.setColour (Faceplate::lilac);
            g.fillRect (cell);
            g.setColour (Faceplate::charcoal.withAlpha (0.2f));
            g.fillRect (cell.withWidth (1.0f));

            const auto lit = meterMode == 0 ? 16 - row <= inSegs
                           : meterMode == 2 ? row < grSegs
                                            : selected;
            juce::Colour ledColour, ledBorder;
            if (meterMode == 2)      { ledColour = juce::Colour (0xfffb7185); ledBorder = juce::Colour (0xfffecdd3); }
            else if (meterMode == 0) { ledColour = row < 2 ? juce::Colour (0xfff43f5e) : juce::Colour (0xff34d399);
                                       ledBorder = row < 2 ? juce::Colour (0xfffecdd3) : juce::Colour (0xffa7f3d0); }
            else                     { ledColour = isA ? juce::Colour (0xfffbbf24) : juce::Colour (0xff22d3ee);
                                       ledBorder = isA ? juce::Colour (0xfffef3c7) : juce::Colour (0xffcffafe); }

            const juce::Rectangle<float> led (cell.getX() + 9.0f, cell.getCentreY() - 5.0f, 10.0f, 10.0f);
            if (lit)
            {
                Faceplate::drawGlow (g, led, ledColour.withAlpha (0.9f), 8.0f);
                g.setColour (ledColour);
                g.fillEllipse (led);
                g.setColour (ledBorder);
            }
            else
            {
                g.setColour (juce::Colour (0xff8e7f97).withAlpha (0.6f));
                g.fillEllipse (led);
                g.setColour (juce::Colour (0xff6f6178).withAlpha (0.5f));
            }
            g.drawEllipse (led.reduced (0.5f), 1.0f);

            g.setColour (juce::Colour (0xff1b1d22));
            g.setFont (Faceplate::monoBold (11.0f));
            g.drawText ("-" + juce::String (row + 1), cell.withTrimmedRight (8.0f), juce::Justification::centredRight, false);
        }
    }
    g.setColour (juce::Colour (0xff121417));
    g.drawRoundedRectangle (matrix.reduced (0.5f), 20.0f, 1.0f);

    // Wave-shape tab, rows 9-16
    for (int i = 0; i < 8; ++i)
    {
        const auto area = rowArea (waveX, waveWidth, i, firstWaveY);
        const auto selected = modEnabled && i == modShape;
        if (selected)
        {
            g.setColour (juce::Colour (0xff2c333f));
            g.fillRoundedRectangle (area, 4.0f);
        }
        waveIcons[i][selected ? 1 : 0]->drawWithin (g, area.withSizeKeepingCentre (14.0f, 12.0f), juce::RectanglePlacement::centred, 1.0f);
    }

    // INPUT / FX / G.R. switch
    g.setColour (juce::Colour (0xff0b0d10));
    g.fillRoundedRectangle (meterBox, 4.0f);
    g.setColour (juce::Colour (0xff2d323c));
    g.drawRoundedRectangle (meterBox.reduced (0.5f), 4.0f, 1.0f);
    g.setFont (Faceplate::tracked (Faceplate::monoBold (10.0f), 0.05f));
    for (int i = 0; i < 3; ++i)
    {
        const auto selected = meterMode == i;
        if (selected)
        {
            g.setColour (Faceplate::lilac);
            g.fillRoundedRectangle (meterButtons[i], 2.0f);
        }
        g.setColour (selected ? juce::Colour (0xff15171a) : juce::Colour (0xff8b93a1));
        g.drawText (meterLabels[i], meterButtons[i], juce::Justification::centred, false);
    }
    g.setColour (juce::Colour (0xffb6bdc8));
    g.setFont (Faceplate::tracked (Faceplate::monoBold (9.5f), 0.05f));
    g.drawText ("INPUT / FX / G.R.", juce::Rectangle<float> (0.0f, 465.5f, (float) width, 12.0f), juce::Justification::centred, false);
}

void LedColumn::mouseDown (const juce::MouseEvent& e)
{
    pressPosition = e.getPosition();
}

void LedColumn::mouseUp (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition().toFloat();
    if (pos.getDistanceFrom (pressPosition.toFloat()) > 4.0f)
        return;

    for (int row = 0; row < 16; ++row)
    {
        if (! rowArea (iconX, iconWidth, row, firstRowY).contains (pos))
            continue;

        // Clicking the selected effect again bypasses that engine.
        const auto isA = row < 8;
        const auto idx = row % 8;
        const auto bypassId = isA ? "engineABypassed" : "engineBBypassed";
        const auto effectId = isA ? "engineAEffect" : "engineBEffect";
        const auto nextBypassed = value (bypassId) < 0.5f && (int) value (effectId) == idx;
        setParameterFromFaceplate (state, bypassId, nextBypassed ? 1.0f : 0.0f);
        setParameterFromFaceplate (state, effectId, (float) idx);
        return;
    }

    for (int i = 0; i < 8; ++i)
    {
        if (! rowArea (waveX, waveWidth, i, firstWaveY).contains (pos))
            continue;

        // Clicking the selected shape again turns the clock modulation off.
        const auto nextEnabled = ! (value ("engineBModEnabled") > 0.5f && (int) value ("engineBModShape") == i);
        setParameterFromFaceplate (state, "engineBModEnabled", nextEnabled ? 1.0f : 0.0f);
        setParameterFromFaceplate (state, "engineBModShape", (float) i);
        return;
    }

    for (int i = 0; i < 3; ++i)
        if (meterButtons[i].contains (pos))
            setParameterFromFaceplate (state, "meterMode", (float) i);
}
