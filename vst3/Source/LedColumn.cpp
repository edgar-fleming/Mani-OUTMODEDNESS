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
    // Shimmer: a scatter of seven stars, as on the hardware
    FILL "<polygon points=\"2.6,2.7 3.3,4.4 5.2,4.6 3.8,5.8 4.2,7.6 2.6,6.6 1.0,7.6 1.4,5.8 0.0,4.6 1.9,4.4\"/><polygon points=\"7.6,0.5 8.4,2.3 10.4,2.5 8.8,3.8 9.3,5.7 7.6,4.7 5.9,5.7 6.4,3.8 4.8,2.5 6.8,2.3\"/><polygon points=\"12.2,2.8 12.9,4.5 14.7,4.6 13.3,5.8 13.7,7.5 12.2,6.6 10.7,7.5 11.1,5.8 9.7,4.6 11.5,4.5\"/><polygon points=\"16.2,1.2 16.8,2.7 18.5,2.9 17.2,3.9 17.6,5.5 16.2,4.7 14.8,5.5 15.2,3.9 13.9,2.9 15.6,2.7\"/><polygon points=\"3.8,9.9 4.6,11.7 6.6,11.9 5.0,13.2 5.5,15.1 3.8,14.1 2.1,15.1 2.6,13.2 1.0,11.9 3.0,11.7\"/><polygon points=\"9.2,8.4 9.9,10.0 11.6,10.1 10.3,11.2 10.7,12.9 9.2,12.0 7.7,12.9 8.1,11.2 6.8,10.1 8.5,10.0\"/><polygon points=\"14.4,10.0 15.2,11.9 17.3,12.1 15.7,13.4 16.2,15.4 14.4,14.3 12.6,15.4 13.1,13.4 11.5,12.1 13.6,11.9\"/></g>",
    // Chorus + Reverb: two solid overlapping discs with the overlap cut out, as on the hardware
    FILL "<path fill-rule=\"evenodd\" d=\"M2 9a4.5 4.5 0 1 0 9 0a4.5 4.5 0 1 0 -9 0zM7 9a4.5 4.5 0 1 0 9 0a4.5 4.5 0 1 0 -9 0z\"/></g>",
    // 4 Track: a cassette 4-track recorder (knobs, faders, tape window, transport buttons), as on the hardware
    FILL "<path fill-rule=\"evenodd\" d=\"M1 3.5h16v11h-16zM2 5.3h1v1h-1zM2 7h1v1h-1zM2 9.2h1v4h-1zM3.75 5.3h1v1h-1zM3.75 7h1v1h-1zM3.75 9.2h1v4h-1zM5.5 5.3h1v1h-1zM5.5 7h1v1h-1zM5.5 9.2h1v4h-1zM7.25 5.3h1v1h-1zM7.25 7h1v1h-1zM7.25 9.2h1v4h-1zM10 7.2h5.6v3.4h-5.6zM11 8.6h1v1h-1zM13.6 8.6h1v1h-1zM10 12.1h1.1v1.1h-1.1zM11.5 12.1h1.1v1.1h-1.1zM13 12.1h1.1v1.1h-1.1zM14.5 12.1h1.1v1.1h-1.1z\"/></g>",
    // Reverse: six bars swelling up to a tall last one, as on the hardware
    FILL "<rect x=\"1\" y=\"11\" width=\"1.75\" height=\"2\"/><rect x=\"3.7\" y=\"10.45\" width=\"1.75\" height=\"2.55\"/><rect x=\"6.4\" y=\"9.9\" width=\"1.75\" height=\"3.1\"/><rect x=\"9.1\" y=\"8.95\" width=\"1.75\" height=\"4.05\"/><rect x=\"11.8\" y=\"7.85\" width=\"1.75\" height=\"5.15\"/><rect x=\"14.5\" y=\"6.1\" width=\"1.75\" height=\"6.9\"/></g>",
    // Bitcrush + Flanger: a screen showing an eye over a wave, as on the hardware
    STROKE(1) "<rect x=\"1.5\" y=\"2.5\" width=\"15\" height=\"11.5\"/><path d=\"M3.8 12.2C5 8.6 6.4 8.6 7.4 10.4S9.6 12.6 11 10.6 13.4 8.4 14.6 9.6\"/></g>"
    FILL "<path fill-rule=\"evenodd\" d=\"M5.2 6.4Q9.2 2.4 13.2 6.4Q9.2 10.4 5.2 6.4zM7.9 6.4a1.3 1.3 0 1 0 2.6 0a1.3 1.3 0 1 0 -2.6 0zM8.7 6.4a0.5 0.5 0 1 0 1 0a0.5 0.5 0 1 0 -1 0z\"/></g>",
    // Fuzz + Tremolo: a row of flames with a scalloped base, as on the hardware
    FILL "<path d=\"M1 12.4L1.2 9.4C0.9 7.2 2.2 5.6 3.4 3.4C3.6 5.4 4.4 6.6 5 7.8C5.2 6.6 5.8 5.6 6.8 4.6C6.8 6.2 7.6 7.2 8.4 8C8.8 6.4 9.6 5 10.4 3.8C10.6 5.6 11.2 6.8 11.8 7.6C12.2 5.6 13 3.6 14.2 2.2C14.2 4.8 16.4 6.6 16.6 9.4L16.6 12.4Q15.6 13.6 14.6 12.6Q13.6 13.6 12.6 12.6Q11.6 13.6 10.6 12.6Q9.6 13.6 8.6 12.6Q7.6 13.6 6.6 12.6Q5.6 13.6 4.6 12.6Q3.6 13.6 2.6 12.6Q1.8 13.4 1 12.4z\"/></g>",
    // Microlooper: two arrows chasing each other round a loop, as on the hardware
    STROKE(1.5) "<path d=\"M8 5.6H5.2A3.4 3.4 0 0 0 5.2 12.4H7M10 12.4H12.8A3.4 3.4 0 0 0 12.8 5.6H11\"/></g>"
    FILL "<polygon points=\"7.8,3.9 10,5.6 7.8,7.3\"/><polygon points=\"10.2,10.7 8,12.4 10.2,14.1\"/></g>",
};

const char* engineBSvg[] = {
    // Delay: two tape reels in a pill, as on the hardware
    FILL "<path fill-rule=\"evenodd\" d=\"M4.43 5.57H13.57A3.43 3.43 0 0 1 13.57 12.43H4.43A3.43 3.43 0 0 1 4.43 5.57zM4.05 9a0.55 0.55 0 1 0 1.1 0a0.55 0.55 0 1 0 -1.1 0zM3.75 7.1a0.85 0.85 0 1 0 1.7 0a0.85 0.85 0 1 0 -1.7 0zM5.4 9.95a0.85 0.85 0 1 0 1.7 0a0.85 0.85 0 1 0 -1.7 0zM2.1 9.95a0.85 0.85 0 1 0 1.7 0a0.85 0.85 0 1 0 -1.7 0zM12.85 9a0.55 0.55 0 1 0 1.1 0a0.55 0.55 0 1 0 -1.1 0zM12.55 7.1a0.85 0.85 0 1 0 1.7 0a0.85 0.85 0 1 0 -1.7 0zM14.2 9.95a0.85 0.85 0 1 0 1.7 0a0.85 0.85 0 1 0 -1.7 0zM10.9 9.95a0.85 0.85 0 1 0 1.7 0a0.85 0.85 0 1 0 -1.7 0zM7.6 6.2H10.4V7H9.5V11H10.4V11.8H7.6V11H8.5V7H7.6z\"/></g>",
    // Reverb: a cube tipped in perspective, as on the hardware
    STROKE(1.2) "<polygon points=\"2.9,4.42 9.18,3.3 16.5,5.81 15.8,12.23 9.88,14.68 1.5,11.54\"/><polyline points=\"2.9,4.42 10.22,8.05 16.5,5.81\"/><line x1=\"10.22\" y1=\"8.05\" x2=\"9.88\" y2=\"14.68\"/></g>",
    // Distortion: a lightning bolt lying on its side, as on the hardware
    FILL "<polygon points=\"1,9.44 8.76,7.01 8.28,8.71 11.91,6.38 11.19,9.19 16.76,6.87 17,9.78 10.22,11.62 10.46,9.92 7.31,11.13 7.79,9.58\"/></g>",
    // Ducked Reverb: a block with a ducking curve cut out of it, as on the hardware
    FILL "<path d=\"M1 5.29H5.57V11.86H8.43C10 11.86 10.4 5.29 11.86 5.29H17V12.71H1z\"/></g>",
    // Glitch: seven bars broken into pieces, as on the hardware
    FILL "<rect x=\"1.00\" y=\"4.69\" width=\"1.1\" height=\"3.59\"/><rect x=\"1.00\" y=\"11.32\" width=\"1.1\" height=\"2.10\"/><rect x=\"3.32\" y=\"4.58\" width=\"1.1\" height=\"1.77\"/><rect x=\"3.32\" y=\"9.22\" width=\"1.1\" height=\"4.20\"/><rect x=\"5.97\" y=\"7.18\" width=\"1.1\" height=\"6.24\"/><rect x=\"8.45\" y=\"4.58\" width=\"1.1\" height=\"8.83\"/><rect x=\"10.94\" y=\"4.58\" width=\"1.1\" height=\"5.91\"/><rect x=\"13.53\" y=\"4.58\" width=\"1.1\" height=\"3.97\"/><rect x=\"13.53\" y=\"11.32\" width=\"1.1\" height=\"2.10\"/><rect x=\"15.90\" y=\"4.58\" width=\"1.1\" height=\"1.77\"/><rect x=\"15.90\" y=\"9.22\" width=\"1.1\" height=\"4.20\"/></g>",
    // Vintage Pitch: a rack unit with knobs, a display and slots, as on the hardware
    FILL "<path fill-rule=\"evenodd\" d=\"M1 6.6H17V11.45H1zM2.95 8.53a0.55 0.55 0 1 0 1.1 0a0.55 0.55 0 1 0 -1.1 0zM5.16 8.53a0.55 0.55 0 1 0 1.1 0a0.55 0.55 0 1 0 -1.1 0zM12.93 8.53a0.55 0.55 0 1 0 1.1 0a0.55 0.55 0 1 0 -1.1 0zM15.29 8.53a0.55 0.55 0 1 0 1.1 0a0.55 0.55 0 1 0 -1.1 0zM8.39 7.92H11.22V9.24H8.39zM4.53 10.6H7.83V11.15H4.53zM8.77 10.6H11.6V11.15H8.77zM13.25 10.6H16.3V11.15H13.25z\"/></g>",
    // Pitch Delay: a creature giving off sound waves, as on the hardware
    FILL "<path fill-rule=\"evenodd\" d=\"M2.5 6.28H8.36A1.5 1.5 0 0 1 9.86 7.78V8.67A1.5 1.5 0 0 1 8.36 10.17H2.5A1.5 1.5 0 0 1 1 8.67V7.78A1.5 1.5 0 0 1 2.5 6.28zM6.85 8.22a0.5 0.5 0 1 0 1 0a0.5 0.5 0 1 0 -1 0zM8.4 8.22a0.5 0.5 0 1 0 1 0a0.5 0.5 0 1 0 -1 0z\"/><path d=\"M1.65 10H2.51V12.11H1.65zM3.03 10H3.81V12.11H3.03zM5.1 10H5.97V12.11H5.1zM6.83 10H7.61V12.11H6.83z\"/></g>"
    STROKE(0.8) "<path d=\"M10.94 7.7Q13.26 9 10.94 10.3M12.88 6.5Q15.9 9 12.88 11.3M15.13 5.7Q17.87 9 15.13 12.3\"/></g>",
    // Riser: a long, shallow ramp, as on the hardware
    FILL "<polygon points=\"1,13 17,5 17,13\"/></g>",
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
            g.setFont (Faceplate::monoBold (12.0f));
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
    g.setFont (Faceplate::tracked (Faceplate::monoBold (11.0f), 0.05f));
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
    g.setFont (Faceplate::tracked (Faceplate::monoBold (10.5f), 0.05f));
    g.drawText ("INPUT / FX / G.R.", juce::Rectangle<float> (0.0f, 465.5f, (float) width, 13.0f), juce::Justification::centred, false);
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
