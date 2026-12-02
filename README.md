# OUTMODEDNESS

**A free dual-engine, reclockable multi-effect. VST3 and AU for macOS.**

![OUTMODEDNESS faceplate](renders/outmodedness-faceplate@4x.png)

OUTMODEDNESS is built on one trick from digital hardware: change the clock speed of the whole effect, and time and pitch move together. Play MIDI notes into it and Engine A's reverbs and delays follow the keyboard, so you can play a reverb tail like an instrument. Engine B swings its own clock with an LFO, and a compressor or expander sits at the end.

![Formats](https://img.shields.io/badge/formats-VST3%20%7C%20AU-informational)
![Platform](https://img.shields.io/badge/platform-macOS%2011%2B%20(Intel%20%7C%20Apple%20Silicon)-lightgrey)
![License](https://img.shields.io/badge/license-AGPLv3-green)

## Install

1. Download the latest **OUTMODEDNESS-macOS-….zip** from [Releases](../../releases) and unzip it.
2. Copy `OUTMODEDNESS.vst3` to `~/Library/Audio/Plug-Ins/VST3` and/or `OUTMODEDNESS.component` to `~/Library/Audio/Plug-Ins/Components`.
3. OUTMODEDNESS isn't notarized by Apple, so macOS blocks downloaded copies. Run this once in Terminal:

   ```bash
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/OUTMODEDNESS.vst3 ~/Library/Audio/Plug-Ins/Components/OUTMODEDNESS.component
   ```

4. Restart your DAW. OUTMODEDNESS appears under **Mani**.

Works in any DAW that hosts VST3 or AU plugins, on macOS 11 or newer (Intel and Apple Silicon). In Logic and GarageBand it is a MIDI-controlled effect, so you can play notes into it.

## Getting started

1. Pick an effect for each engine with its step button (above the Engine A and Engine B footswitches), or click its icon in the LED column on the right.
2. Set **A MIX** and **B MIX**, then shape each effect with knobs **1** and **2**. Their labels change with the effect.
3. Play notes from a MIDI keyboard into the plugin. **C4** runs Engine A at normal speed. Higher notes speed its clock up and brighten it; lower notes slow it down into a darker, crunchier sound. Pitch bend works too.
4. Turn a reverb's **DECAY** or a delay's **FDBK** all the way up and it runs away into a self-sustaining drone. Turn it back down to stop it. It can get loud, so keep **OUTPUT** close.

## The controls

The faceplate has three colour zones: charcoal for Engine A, mint for Engine B and lilac for the dynamics. Sound runs through the input stage, the two engines, then the dynamics.

| Control | What it does |
|---|---|
| **INPUT** | Level into the input stage, −14 to +6.8 dB. A limiter and then a soft clipper keep it musical when pushed. The LEDs beside the knob light yellow when the limiter works and red when the clipper does. |
| **A MIX** | Blends the dry signal with Engine A. |
| **1 / 2** | Each engine's two effect controls. The labels follow the effect (see [Effects](#effects)). |
| **3/DYNAMIC** | How much your playing level moves the target on the chip below it. Engine A: **→CLOCK**, **→DECAY**, **→TONE** or **→MIX**. Engine B: **→DPTH**, **→RATE**, **→FDBK** or **→MIX**. Turn it left to move the target the other way. |
| **B MIX** | Blends the dry signal with Engine B. The **½× / 1× / 2×** chip below it sets Engine B's clock speed. |
| **DEPTH** | How far the clock modulation swings Engine B's clock. |
| **MOD RATE** | How fast it swings, 0.08–11 Hz. Step through 8 shapes with the wave button: sine, triangle, square, pulse, ramp up, ramp down, chaos and envelope. |
| **L=R / L/R INV / L/R DRIFT** | Stereo clock modulation: both sides together, mirrored, or drifting apart. |
| **A→B / B→A / A+B** | Routing: Engine A into B, B into A, or both in parallel. |
| **EXT SC** | Level of your DAW's sidechain input. |
| **INT / EXT** | Whether the 3/DYNAMIC knobs and the dynamics follow the plugin's own input (**INT**) or the sidechain (**EXT**). |
| **COMP / EXP** | Compressor or expander. |
| **THRESHOLD** | −48 to 0 dB. |
| **ATTACK / RELEASE** | 1–150 ms and 20–900 ms. |
| **RATIO** | 1:1 to 20:1. |
| **GAIN** | Make-up gain after the dynamics, 0 to +20 dB. |
| **OUTPUT** | Final level, 0–180%. |

**Footswitches**, left to right:

| Footswitch | What it does |
|---|---|
| **Engine A** | Engine A on or off. The ring lights when it's on. |
| **Engine B** | Engine B on or off. The two small LEDs beside it show the left and right clock modulation. |
| **Dynamics** | The compressor or expander on or off. |
| **Tap** | Tap tempo. Its light blinks on the beat, and the tempo sets the delay time of Tape Delay and Dual Delay. |

**Lights:**
- **LED column:** rows 1–8 are Engine A's effects and rows 9–16 are Engine B's. Click one to select it; click the lit one again to turn that engine off.
- **INPUT / FX / G.R.:** turns the column into an input meter or a gain-reduction meter. **FX** shows the effects.

The menu in the top-left corner sets the window size, 100% down to 50%. Drive, 18V headroom, dynamics before or after the engines, Engine A's base clock and portamento, a freeze latch and host tempo sync are available as DAW automation.

## Effects

| Engine A | 1 | 2 |
|---|---|---|
| **Hall Reverb** | Decay | Damp |
| **Shimmer Verb** | Decay | Shim (adds an octave and a second octave) |
| **BBD Chorus** | Rate | Depth |
| **Tape Delay** | Time | Fdbk |
| **Lo-Fi Crunch** | Bits | Grit |
| **Comb Resonator** | Res | Spread |
| **Spectral Freeze** | Freeze | Blur |
| **Spring Tank** | Tension | Drip |

| Engine B | 1 | 2 |
|---|---|---|
| **Dual Delay** | Time | Fdbk |
| **Granular Cloud** | Grain | Fdbk |
| **Phaser Matrix** | Center | Res |
| **Flanger Jet** | Manual | Fdbk |
| **Clock Crush** | Decim | Edge |
| **Freq Shifter** | Shift | Fdbk |
| **Formant Filter** | Cutoff | Res |
| **Reverse Echo** | Window | Fdbk |

Hall Reverb, Shimmer Verb, Spring Tank, Tape Delay and Dual Delay feed back past 100% at the top of their knob. Saturation inside the loop keeps the drone from exploding.

Engine A runs on its own internal clock, so its delay times and pitches stay the same at any sample rate, 44.1–192 kHz.

## Building from source

You need Xcode's command-line tools, CMake 3.22 or newer, and git. JUCE is downloaded automatically on the first build.

```bash
cmake -S vst3 -B vst3/build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build vst3/build --target Outmodedness_All -j8
```

The build installs the plugins into `~/Library/Audio/Plug-Ins` automatically. Restart your DAW afterwards.

## License

OUTMODEDNESS is free and open source, released under the **GNU Affero General Public License v3.0** (see [LICENSE](LICENSE)). It isn't for sale. You may use, change and share it, and anyone who distributes a modified version must share their source under the same licence.

Built with [JUCE](https://juce.com). Fonts: DM Sans and IBM Plex Mono (SIL Open Font License, included in `vst3/Resources/Fonts`). VST is a registered trademark of Steinberg Media Technologies GmbH.

*OUTMODEDNESS is an independent project inspired by a hardware pedal. Any hardware or company names imply no affiliation or endorsement.*
