#include "PluginEditor.h"

namespace
{
// Effect-specific knob labels
const char* engineALabels[8][2] = { { "1 · Decay", "2 · Damp" },  { "1 · Decay", "2 · Shim" },  { "1 · Chorus", "2 · Room" },
                                    { "1 · Drive", "2 · Wow" },  { "1 · Gate", "2 · Fdbk" },   { "1 · Crush", "2 · Flange" },
                                    { "1 · Fuzz", "2 · Trem" }, { "1 · Thresh", "2 · Length" } };
const char* engineBLabels[8][2] = { { "1 · Time", "2 · Fdbk" },   { "1 · Blend", "2 · Decay" },  { "1 · Drive", "2 · Texture" },
                                    { "1 · Duck", "2 · Decay" }, { "1 · Size", "2 · Chance" },  { "1 · Pitch", "2 · Fdbk" },
                                    { "1 · Shift", "2 · Fdbk" },  { "1 · Rise", "2 · Wash" } };

// Knob readout formats. jsRound rounds halves up, as JavaScript's Math.round does.
double jsRound (double v) { return std::floor (v + 0.5); }
juce::String fixed (double v, int decimals) { return juce::String (v, decimals); }

std::function<juce::String (double)> percentOf (double min, double max)
{
    return [=] (double v) { return juce::String ((int) jsRound ((v - min) / (max - min) * 100.0)) + "%"; };
}
juce::String signedPercent (double v) { return (v > 0.0 ? "+" : "") + juce::String ((int) jsRound (v * 100.0)) + "%"; }

// Colour zones of the knob matrix, as SVG paths in a 576 x 368 box
const char* outerFramePath = "M 114 2 H 558 A 16 16 0 0 1 574 18 V 192 A 16 16 0 0 1 558 208 H 478 V 350 A 16 16 0 0 1 462 366 H 304 A 16 16 0 0 1 288 350 V 314 H 18 A 16 16 0 0 1 2 298 V 121 A 16 16 0 0 1 18 105 H 98 V 18 A 16 16 0 0 1 114 2 Z";
const char* mintZonePath = "M 496 3 H 557 A 16 16 0 0 1 573 19 V 190 A 16 16 0 0 1 557 206 H 115 A 16 16 0 0 1 99 190 V 121 A 16 16 0 0 1 115 105 H 464 A 16 16 0 0 0 480 89 V 19 A 16 16 0 0 1 496 3 Z";
const char* lilacZonePath = "M 19 105 H 80 A 16 16 0 0 1 96 121 V 193 A 16 16 0 0 0 112 209 H 461 A 16 16 0 0 1 477 225 V 349 A 16 16 0 0 1 461 365 H 306 A 16 16 0 0 1 290 349 V 313 H 19 A 16 16 0 0 1 3 297 V 121 A 16 16 0 0 1 19 105 Z";
const juce::Point<float> zonesOrigin { 53.0f, 180.3f };

// The shadow a round control casts on the panel, lit from above: a tight, dark contact shadow
// where it sits on the panel, and a wider, fainter one falling below it. `height` is how far the
// control stands off the panel in pixels; taller controls cast longer, softer shadows.
void drawCastShadow (juce::Graphics& g, juce::Rectangle<float> body, float height)
{
    juce::Path outline;
    outline.addEllipse (body);
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), juce::roundToInt (height * 0.6f) + 1,
                      { 0, juce::roundToInt (height * 0.3f) }).drawForPath (g, outline);
    juce::DropShadow (juce::Colours::black.withAlpha (0.3f), juce::roundToInt (height * 3.0f),
                      { 0, juce::roundToInt (height * 1.6f) }).drawForPath (g, outline);
}

// The window scale is saved with the song as a property of the plugin's state (not a
// parameter, so it doesn't show up as automation).
const juce::Identifier uiScaleProperty { "uiScale" };
} // namespace

OutmodednessEditor::OutmodednessEditor (OutmodednessProcessor& p)
    : AudioProcessorEditor (p),
      pluginProcessor (p),
      state (p.parameters),
      routingChip (*state.getParameter ("routing"), juce::StringArray { Faceplate::text ("A→B"), Faceplate::text ("B→A"), Faceplate::text ("A+B") },
                   { juce::Colour (0xff0b0c0e), juce::Colour (0xff3c424d), juce::Colour (0xffcbd2dc) }),
      engineADynTargetChip (*state.getParameter ("engineADynTarget"), juce::StringArray { Faceplate::text ("→CLOCK"), Faceplate::text ("→DECAY"), Faceplate::text ("→TONE"), Faceplate::text ("→MIX") },
                            { juce::Colour (0xff0b0c0e), juce::Colour (0xff3c424d), juce::Colour (0xfffcd34d) }),
      stereoModeChip (*state.getParameter ("engineBStereoMode"), juce::StringArray { Faceplate::text ("L=R"), Faceplate::text ("L/R INV"), Faceplate::text ("L/R DRIFT") },
                      { Faceplate::charcoal, juce::Colours::transparentBlack, Faceplate::mint }),
      engineBDynTargetChip (*state.getParameter ("engineBDynTarget"), juce::StringArray { Faceplate::text ("→DPTH"), Faceplate::text ("→RATE"), Faceplate::text ("→FDBK"), Faceplate::text ("→MIX") },
                            { Faceplate::charcoal, juce::Colours::transparentBlack, Faceplate::mint }),
      // Engine B clock speed, under B MIX where the hardware has its half/double switch.
      clockSpeedChip (*state.getParameter ("engineBClockSpeed"), juce::StringArray { Faceplate::text ("½×"), Faceplate::text ("1×"), Faceplate::text ("2×") },
                      { Faceplate::charcoal, juce::Colours::transparentBlack, Faceplate::mint }),
      // Tempo source, above the TAP footswitch where the other footswitches have their pushbuttons.
      dawSyncChip (*state.getParameter ("midiClockSync"), juce::StringArray { "TAP", "DAW SYNC" },
                   { juce::Colour (0xff0b0c0e), juce::Colour (0xff3c424d), juce::Colour (0xffcbd2dc) }),
      dynamicsModeSwitch (*state.getParameter ("dynamicsMode"), "COMP / EXP"),
      sidechainSwitch (*state.getParameter ("sidechainSource"), "INT / EXT"),
      ledColumn (p.parameters)
{
    setLookAndFeel (&lookAndFeel);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);

    // Knobs: position, size, readout format and double-click reset value.
    addKnob ("inputGain", 79, 203, 56, false, [] (double v) { return fixed (20.0 * std::log10 (v), 1) + "dB"; }, 1.0, "INPUT");
    addKnob ("engineAMix", 171, 203, 52, true, percentOf (0, 1), 0.62, "A MIX");
    engineAParam1 = &addKnob ("engineAParam1", 266, 203, 54, true, percentOf (0, 1), 0.78, {});
    engineAParam2 = &addKnob ("engineAParam2", 362, 203, 54, true, percentOf (0, 1), 0.36, {});
    addKnob ("engineADynAmount", 459, 203, 52, true, signedPercent, 0.0, "3/DYNAMIC");
    addKnob ("engineBMix", 554, 203, 54, false, percentOf (0, 1), 0.45, "B MIX");
    addKnob ("sidechainSens", 74, 308, 54, false, percentOf (0, 1), 0.7, "EXT SC");
    addKnob ("engineBModDepth", 170, 308, 54, false, percentOf (0, 1), 0.36, "DEPTH").setShowsWaveIcon (true);
    addKnob ("engineBModRate", 267, 308, 52, false, [] (double v) { return fixed (0.08 + v * v * 11.0, 1) + "Hz"; }, 0.3, "MOD RATE");
    engineBParam1 = &addKnob ("engineBParam1", 362, 308, 54, false, percentOf (0, 1), 0.42, {});
    engineBParam2 = &addKnob ("engineBParam2", 458, 308, 54, false, percentOf (0, 1), 0.48, {});
    addKnob ("engineBDynAmount", 555, 308, 52, false, signedPercent, 0.0, "3/DYNAMIC");
    addKnob ("dynamicsThreshold", 74, 418, 54, false, [] (double v) { return juce::String ((int) std::round (v)) + "dB"; }, -18.0, "THRESHOLD");
    addKnob ("dynamicsAttack", 170, 418, 54, false, [] (double v) { return juce::String ((int) jsRound (v * 1000.0)) + "ms"; }, 0.012, "ATTACK");
    addKnob ("dynamicsRelease", 266, 418, 54, false, [] (double v) { return juce::String ((int) jsRound (v * 1000.0)) + "ms"; }, 0.22, "RELEASE");
    addKnob ("dynamicsRatio", 362, 418, 54, false, [] (double v) { return fixed (v, 1) + ":1"; }, 4.5, "RATIO");
    addKnob ("dynamicsMakeup", 458, 418, 54, false, [] (double v) { return "+" + fixed (v, 1) + "dB"; }, 4.0, "GAIN");
    addKnob ("outputGain", 554, 418, 54, false, [] (double v) { return juce::String ((int) jsRound (v * 100.0)) + "%"; }, 1.0, "OUTPUT");

    for (auto* c : std::initializer_list<juce::Component*> { &routingChip, &engineADynTargetChip, &stereoModeChip, &engineBDynTargetChip,
                                                            &dynamicsModeSwitch, &sidechainSwitch, &stepEngineA, &stepEngineB, &stepWave,
                                                            &clockSpeedChip, &dawSyncChip, &modulationLedLeft, &modulationLedRight, &engineAStomp, &engineBStomp, &dynamicsStomp,
                                                            &tapStomp, &ledColumn })
        addAndMakeVisible (c);

    routingChip.setTooltip (Faceplate::text ("Cycle Routing: A→B / B→A / Parallel"));
    engineADynTargetChip.setTooltip ("Cycle Engine A Dynamic Modulation Target");
    stereoModeChip.setTooltip ("Toggle L/R Stereo Clock Modulation Phase");
    engineBDynTargetChip.setTooltip ("Cycle Engine B Dynamic Modulation Target");

    stepEngineA.setTooltip (Faceplate::text ("Step Engine A Effect (1–8)"));
    stepEngineA.onClick = [this] { set ("engineABypassed", 0.0f); set ("engineAEffect", (float) (((int) value ("engineAEffect") + 1) % 8)); };
    stepEngineB.setTooltip (Faceplate::text ("Step Engine B Effect (1–8)"));
    stepEngineB.onClick = [this] { set ("engineBBypassed", 0.0f); set ("engineBEffect", (float) (((int) value ("engineBEffect") + 1) % 8)); };
    stepWave.setTooltip (Faceplate::text ("Step Clock Mod Waveform (1–8)"));
    stepWave.onClick = [this] { set ("engineBModEnabled", 1.0f); set ("engineBModShape", (float) (((int) value ("engineBModShape") + 1) % 8)); };

    // engineBClockSpeed choices: 0 = 0.5x, 1 = 1x, 2 = 2x
    clockSpeedChip.setTooltip (Faceplate::text ("Engine B Clock Speed: ½× / 1× / 2×"));
    dawSyncChip.setTooltip ("Tempo: tapped, or follow the DAW (tapping is ignored while synced)");

    // Dark while Engine B or its modulation is off; otherwise half-lit at rest, swinging
    // brighter and dimmer with the modulation.
    const auto modulationBrightness = [this] (const std::atomic<float>& mod)
    {
        if (value ("engineBBypassed") > 0.5f || value ("engineBModEnabled") < 0.5f)
            return 0.0f;
        return 0.5f + 0.5f * mod.load();
    };
    modulationLedLeft.setTooltip ("Engine B Left Clock Modulation");
    modulationLedLeft.brightness = [this, modulationBrightness] { return modulationBrightness (pluginProcessor.meterModL); };
    modulationLedRight.setTooltip ("Engine B Right Clock Modulation");
    modulationLedRight.brightness = [this, modulationBrightness] { return modulationBrightness (pluginProcessor.meterModR); };

    engineAStomp.setTooltip ("Engine A Bypass");
    engineAStomp.isLit = [this] { return value ("engineABypassed") < 0.5f; };
    engineAStomp.onClick = [this] { set ("engineABypassed", value ("engineABypassed") < 0.5f ? 1.0f : 0.0f); };
    engineBStomp.setTooltip ("Engine B Bypass");
    engineBStomp.isLit = [this] { return value ("engineBBypassed") < 0.5f; };
    engineBStomp.onClick = [this] { set ("engineBBypassed", value ("engineBBypassed") < 0.5f ? 1.0f : 0.0f); };
    dynamicsStomp.setTooltip ("Dynamics Bypass");
    dynamicsStomp.isLit = [this] { return value ("dynamicsBypassed") < 0.5f; };
    dynamicsStomp.onClick = [this] { set ("dynamicsBypassed", value ("dynamicsBypassed") < 0.5f ? 1.0f : 0.0f); };
    tapStomp.setTooltip ("Tap Tempo (tap consecutively to set BPM)");
    tapStomp.isLit = [this]
    {
        // Blinks for 90 ms on every beat of the tempo in use, and straight away on a tap.
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto beatMs = 60000.0 / (double) pluginProcessor.tempoInUse.load();
        return now < tapFlashUntil || std::fmod (now - beatAnchorMs, beatMs) < 90.0;
    };
    tapStomp.onClick = [this] { tapTempo(); };

    // Window scale menu: item IDs are tenths, so ID 10 = 100% and ID 5 = 50%.
    for (int tenths = 15; tenths >= 5; --tenths)
        scaleMenu.addItem (juce::String (tenths * 10) + "%", tenths);
    scaleMenu.setTooltip ("Window size");
    scaleMenu.setWantsKeyboardFocus (false);
    scaleMenu.setMouseClickGrabsKeyboardFocus (false);
    scaleMenu.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff17191d));
    scaleMenu.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3c424d));
    scaleMenu.setColour (juce::ComboBox::textColourId, juce::Colour (0xffcbd2dc));
    scaleMenu.setColour (juce::ComboBox::arrowColourId, juce::Colour (0xffcbd2dc));
    scaleMenu.onChange = [this]
    {
        const auto scale = (float) scaleMenu.getSelectedId() / 10.0f;
        state.state.setProperty (uiScaleProperty, scale, nullptr);
        applyScale (scale);
    };
    addAndMakeVisible (scaleMenu);

    updateEffectLabels();
    setSize (pedalWidth + margin * 2, pedalHeight + margin * 2);

    const auto savedScale = juce::jlimit (0.5f, 1.5f, (float) state.state.getProperty (uiScaleProperty, 1.2f));
    scaleMenu.setSelectedId (juce::roundToInt (savedScale * 10.0f), juce::dontSendNotification);
    applyScale (savedScale);

    startTimerHz (30);
}

OutmodednessEditor::~OutmodednessEditor()
{
    setLookAndFeel (nullptr);
}

FaceplateKnob& OutmodednessEditor::addKnob (const char* paramId, int x, int y, int size, bool onDarkZone,
                                            std::function<juce::String (double)> format, double resetValue, const juce::String& label)
{
    // Every knob is drawn knobGrowth px bigger than its layout size, to read better on screen,
    // and moved by half that so it stays centred on its layout position.
    auto knob = std::make_unique<FaceplateKnob> (state, paramId, size + knobGrowth, onDarkZone, std::move (format), resetValue);
    knob->setLabel (label);
    addAndMakeVisible (*knob);
    knobs.push_back ({ std::move (knob), x - knobGrowth / 2, y - knobGrowth / 2 });
    return *knobs.back().knob;
}

void OutmodednessEditor::applyScale (float scale)
{
    // Scales the whole faceplate and resizes the host window to match.
    setScaleFactor (scale);
    // The menu is scaled back up so it stays readable and clickable at any size.
    scaleMenu.setTransform (juce::AffineTransform::scale (1.0f / scale));
    resized();
}

float OutmodednessEditor::value (const char* id) const
{
    return state.getRawParameterValue (id)->load();
}

void OutmodednessEditor::set (const char* id, float denormalised)
{
    setParameterFromFaceplate (state, id, denormalised);
}

void OutmodednessEditor::updateEffectLabels()
{
    const auto effectA = juce::jlimit (0, 7, (int) value ("engineAEffect"));
    const auto effectB = juce::jlimit (0, 7, (int) value ("engineBEffect"));
    engineAParam1->setLabel (Faceplate::text (engineALabels[effectA][0]));
    engineAParam2->setLabel (Faceplate::text (engineALabels[effectA][1]));
    engineBParam1->setLabel (Faceplate::text (engineBLabels[effectB][0]));
    engineBParam2->setLabel (Faceplate::text (engineBLabels[effectB][1]));
}

void OutmodednessEditor::tapTempo()
{
    // Average the gaps between taps of the last 3.2 s, so the slowest beat (20 BPM, a 3 s gap) still counts.
    const auto now = juce::Time::getMillisecondCounterHiRes();
    tapTimes.erase (std::remove_if (tapTimes.begin(), tapTimes.end(), [now] (double t) { return now - t >= 3200.0; }), tapTimes.end());
    tapTimes.push_back (now);
    tapFlashUntil = now + 90.0;
    beatAnchorMs = now;
    tapStomp.repaint();

    if (tapTimes.size() >= 2)
    {
        const auto averageMs = (tapTimes.back() - tapTimes.front()) / (double) (tapTimes.size() - 1);
        // Kept to 0.1 BPM: at slow tempos a whole BPM is a big jump (22 to 23 BPM moves a beat by 0.12 s).
        set ("bpm", (float) (std::round (juce::jlimit (20.0, 300.0, 60000.0 / averageMs) * 10.0) / 10.0));
    }
}

void OutmodednessEditor::resized()
{
    const auto at = [] (float x, float y) { return juce::Point<int> (juce::roundToInt (x) + margin, juce::roundToInt (y) + margin); };
    const auto inControls = [&] (float x, float y) { return at (x, y - (float) controlsLift); };
    const auto inFootswitchRow = [&] (float x, float y) { return at (x, y - (float) footswitchLift); };

    for (auto& k : knobs)
        k.knob->placeKnobAt (k.x + margin, k.y + margin - controlsLift);

    const auto placeChip = [&] (ChoiceChip& chip, float centreX, float y, int height)
    {
        const auto w = chip.getIdealWidth();
        chip.setBounds (juce::Rectangle<int> (w, height).withPosition (inControls (centreX - (float) w * 0.5f, y)));
    };
    placeChip (routingChip, 197.0f, 267.8f, 16);
    placeChip (engineADynTargetChip, 485.0f, 267.8f, 16);
    placeChip (stereoModeChip, 293.0f, 372.8f, 14);
    placeChip (engineBDynTargetChip, 581.0f, 372.8f, 14);
    placeChip (clockSpeedChip, 581.0f, 270.0f, 14); // below the B MIX readout

    dynamicsModeSwitch.setBounds (juce::Rectangle<int> (74, 42).withPosition (inControls (352.3f, 497.3f)));
    sidechainSwitch.setBounds (juce::Rectangle<int> (61, 42).withPosition (inControls (454.8f, 497.3f)));

    stepEngineA.setBounds (juce::Rectangle<int> (26, 26).withPosition (inFootswitchRow (112.0f, 674.0f)));
    stepEngineB.setBounds (juce::Rectangle<int> (26, 26).withPosition (inFootswitchRow (299.0f, 674.0f)));
    stepWave.setBounds (juce::Rectangle<int> (26, 26).withPosition (inFootswitchRow (353.0f, 674.0f)));
    const auto syncWidth = dawSyncChip.getIdealWidth();
    dawSyncChip.setBounds (juce::Rectangle<int> (syncWidth, 18).withPosition (inFootswitchRow (766.0f - (float) syncWidth * 0.5f, 678.0f)));
    modulationLedLeft.setBounds (juce::Rectangle<int> (18, 18).withPosition (inFootswitchRow (287.0f, 726.0f)));
    modulationLedRight.setBounds (juce::Rectangle<int> (18, 18).withPosition (inFootswitchRow (373.0f, 726.0f)));

    engineAStomp.setTopLeftPosition (inFootswitchRow (97.0f, 716.0f));
    engineBStomp.setTopLeftPosition (inFootswitchRow (311.0f, 716.0f));
    dynamicsStomp.setTopLeftPosition (inFootswitchRow (525.0f, 716.0f));
    tapStomp.setTopLeftPosition (inFootswitchRow (739.0f, 716.0f));

    ledColumn.setTopLeftPosition (inControls (677.0f, 118.5f));

    // Top-left corner, in the dark margin. Its own transform cancels the window scale for its
    // position and size alike, so this is 4px from the corner on screen at any scale.
    scaleMenu.setBounds (4, 4, 76, 20);
}

void OutmodednessEditor::timerCallback()
{
    const auto inL = pluginProcessor.meterInL.exchange (0.0f);
    const auto inR = pluginProcessor.meterInR.exchange (0.0f);
    const auto grDb = pluginProcessor.meterGrDb.exchange (0.0f);
    const auto limiting = pluginProcessor.meterLimiting.exchange (false);
    const auto clipped = pluginProcessor.meterClipped.exchange (false);

    if (limiting != limiterLedOn || clipped != clipLedOn)
    {
        limiterLedOn = limiting;
        clipLedOn = clipped;
        repaint (juce::Rectangle<int> (margin + 55, margin + 212 - controlsLift, 16, 32));
    }
    ledColumn.setMeters (std::max (inL, inR), grDb);

    if ((value ("headroom18V") > 0.5f) != staticFaceplateHeadroom)
        repaint(); // redraws the "9V DC (...)" silkscreen

    updateEffectLabels();

    for (auto* c : std::initializer_list<juce::Component*> { &modulationLedLeft, &modulationLedRight, &engineAStomp, &engineBStomp, &dynamicsStomp, &tapStomp })
        c->repaint();
}

void OutmodednessEditor::paint (juce::Graphics& g)
{
    // The chassis, zones and lettering never change (except the headroom text), and the big
    // soft shadow is slow to draw, so they are drawn once into an image and reused.
    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto headroom18V = value ("headroom18V") > 0.5f;
    if (staticFaceplate.isNull() || ! juce::approximatelyEqual (staticFaceplateScale, scale) || staticFaceplateHeadroom != headroom18V)
    {
        staticFaceplate = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), false);
        juce::Graphics imageGraphics (staticFaceplate);
        imageGraphics.addTransform (juce::AffineTransform::scale (scale));
        paintStaticFaceplate (imageGraphics, headroom18V);
        staticFaceplateScale = scale;
        staticFaceplateHeadroom = headroom18V;
    }
    g.drawImageTransformed (staticFaceplate, juce::AffineTransform::scale (1.0f / scale));

    // Input LEDs left of the INPUT knob, as on the hardware: yellow when the limiter is
    // working, red when the soft clipper is.
    g.setOrigin (margin, margin);
    const auto statusLed = [&g] (float y, bool on, juce::Colour onColour, float glow)
    {
        const juce::Rectangle<float> led (59.0f, y - (float) controlsLift, 8.0f, 8.0f);
        if (on)
            Faceplate::drawGlow (g, led, onColour.withAlpha (0.9f), glow);
        g.setColour (on ? onColour : juce::Colour (0xff484e56));
        g.fillEllipse (led);
        g.setColour (juce::Colour (0xff2b3038));
        g.drawEllipse (led.reduced (0.5f), 1.0f);
    };
    statusLed (216.3f, limiterLedOn, juce::Colour (0xfffacc15), 6.0f);
    statusLed (232.3f, clipLedOn, juce::Colour (0xfff43f5e), 6.0f);
}

void OutmodednessEditor::paintStaticFaceplate (juce::Graphics& g, bool headroom18V)
{
    g.fillAll (juce::Colour (0xff101216));
    g.setOrigin (margin, margin);

    // Protruding top jacks
    for (int i = 0; i < 6; ++i)
    {
        const juce::Rectangle<float> jack (504.0f + (float) i * 60.0f, 0.0f, 24.0f, 12.0f);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff3a3f47), 0.0f, juce::Colour (0xff1d2025), 10.0f));
        g.fillRoundedRectangle (jack, 2.0f);
        g.setColour (juce::Colour (0xff4b525c));
        g.drawRoundedRectangle (jack.reduced (0.5f), 2.0f, 1.0f);
    }

    // Powder-coated grey chassis
    const juce::Rectangle<float> chassis (0.0f, 10.0f, (float) pedalWidth, (float) pedalHeight - 10.0f);
    {
        juce::Path body;
        body.addRoundedRectangle (chassis, 10.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.65f), 60, { 0, 24 }).drawForPath (g, body);
        juce::ColourGradient grey (juce::Colour (0xffa3a9ab), 0.0f, chassis.getY(), juce::Colour (0xff8c9295), 0.0f, chassis.getBottom(), false);
        grey.addColour (0.5, juce::Colour (0xff9a9fa2));
        g.setGradientFill (grey);
        g.fillPath (body);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawHorizontalLine ((int) chassis.getY() + 2, chassis.getX() + 10.0f, chassis.getRight() - 10.0f);
        g.setColour (juce::Colour (0xff6d7377));
        g.drawRoundedRectangle (chassis.reduced (1.0f), 9.0f, 2.0f);
    }

    // Top silkscreen: left group gap 24px, right group gap 40px, then a 15% white rule
    {
        const auto font = Faceplate::tracked (Faceplate::monoSemiBold (11.0f), 0.1f);
        g.setFont (font);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        auto x = 26.0f;
        const auto headroom = Faceplate::text (headroom18V ? "9V DC (±18V DOUBLED)" : "9V DC (9V RAIL)");
        for (const auto& t : { headroom, juce::String ("USB"), Faceplate::text ("MIDI: THRU · OUT · IN") })
        {
            const auto w = juce::GlyphArrangement::getStringWidth (font, t);
            g.drawText (t, juce::Rectangle<float> (x, 36.0f, w + 2.0f, 13.5f), juce::Justification::centredLeft, false);
            x += w + 24.0f;
        }
        x = 866.0f;
        for (const auto& t : { Faceplate::text ("INPUT: R · L"), Faceplate::text ("OUTPUT: R · L"), Faceplate::text ("SIDECHAIN: THRU · IN") })
        {
            const auto w = juce::GlyphArrangement::getStringWidth (font, t);
            g.drawText (t, juce::Rectangle<float> (x - w - 2.0f, 36.0f, w + 2.0f, 13.5f), juce::Justification::centredRight, false);
            x -= w + 40.0f;
        }
        g.setColour (juce::Colours::white.withAlpha (0.15f));
        g.fillRect (26.0f, 62.0f, 840.0f, 1.0f);
    }

    // Vertical wordmarks, tops aligned: MANI (mint letters) and OUTMODEDNESS (mint-to-lilac box)
    {
        g.setFont (Faceplate::monoBold (15.0f));
        g.setColour (Faceplate::mint);
        const auto letters = [&g] (const juce::String& text, float centreX, float top, float step)
        {
            for (int i = 0; i < text.length(); ++i)
                g.drawText (text.substring (i, i + 1), juce::Rectangle<float> (centreX - 10.0f, top + (float) i * step, 20.0f, step),
                            juce::Justification::centred, false);
        };
        letters ("MANI", 31.5f, 114.5f - (float) controlsLift, 20.0f);

        const juce::Rectangle<float> box (839.0f, 114.5f - (float) controlsLift, 27.0f, 209.8f);
        g.setGradientFill (juce::ColourGradient::vertical (Faceplate::mint, box.getY(), Faceplate::lilac, box.getBottom()));
        g.fillRoundedRectangle (box, 2.0f);
        g.setColour (Faceplate::charcoal);
        g.setFont (Faceplate::monoBold (12.0f)); // twelve letters must fit the box, so smaller than MANI
        letters ("OUTMODEDNESS", box.getCentreX(), box.getY() + 8.0f, (box.getHeight() - 16.0f) / 12.0f);
    }

    // Interlocking colour zones behind the knobs
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::translation (zonesOrigin.translated (0.0f, (float) -controlsLift)));
        const auto outer = juce::Drawable::parseSVGPath (outerFramePath);
        g.setColour (Faceplate::charcoal);
        g.fillPath (outer);
        g.strokePath (outer, juce::PathStrokeType (3.0f));
        g.fillRoundedRectangle (99.0f, 3.0f, 379.0f, 100.0f, 16.0f); // Engine A
        g.setColour (Faceplate::mint);
        g.fillPath (juce::Drawable::parseSVGPath (mintZonePath));
        g.setColour (Faceplate::lilac);
        g.fillPath (juce::Drawable::parseSVGPath (lilacZonePath));
    }

    // The knobs', buttons' and footswitches' shadows. They live here rather than in each control's
    // paint() so they can spread past the control's own bounds (which would cut them off square)
    // and be properly blurred, which is too slow to redo every time a knob turns.
    {
        const auto toPedal = [] (juce::Rectangle<float> r) { return r.translated ((float) -margin, (float) -margin); };
        for (const auto& k : knobs)
        {
            const auto bounds = k.knob->getKnobBoundsInParent().toFloat();
            const auto radius = FaceplateLookAndFeel::knobBodyRadius (bounds.getWidth());
            drawCastShadow (g, toPedal (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (bounds.getCentre())), 5.0f);
        }
        for (auto* button : { &stepEngineA, &stepEngineB, &stepWave })
            drawCastShadow (g, toPedal (button->getBounds().toFloat().reduced (1.0f)), 4.0f);
        for (auto* stomp : { &engineAStomp, &engineBStomp, &dynamicsStomp, &tapStomp })
            drawCastShadow (g, toPedal (stomp->getWasherBoundsInParent()), 3.0f);
    }
}
