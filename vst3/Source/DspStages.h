#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

// The four sound stages, in signal order: input stage, Engine A, Engine B, dynamics.
// Every process() works in place on one stereo pair of channel pointers.

//==============================================================================
class ObsolescenceInputStage
{
public:
    struct Params
    {
        double gain;
        double drive;
        bool headroom18V;
    };

    void prepare (double sampleRate);
    void process (float* l, float* r, int numSamples, const Params&);

    // Peaks of the last process() call, and whether the limiter or the soft clipper
    // worked in it, read for the meters and the two input LEDs.
    double peakL = 0.0, peakR = 0.0;
    bool limiting = false;
    bool clipped = false;

private:
    juce::SmoothedValue<double> gain;
    double env = 0.0;
    double envAttack = 0.08, envRelease = 0.002;
};

//==============================================================================
class ObsolescenceEngineA
{
public:
    enum Effect { reverb, shimmer, chorusReverb, fourTrack, reverse, bitcrushFlanger, fuzzTremolo, microlooper };
    enum DynTarget { clock, decay, tone, mix };

    struct Params
    {
        bool bypassed;
        int effect;
        double param1, param2, mix;
        double baseClock, portamento;
        double dynAmount;
        int dynTarget;
    };

    void prepare (double sampleRate);
    void setNoteRatioTarget (double ratio) { noteRatioTarget = juce::jlimit (0.25, 4.0, ratio); }
    void process (float* l, float* r, const float* sidechain, int numSamples, const Params&);

private:
    void stepDsp (double inL, double inR, double p1, double p2, const Params&, double& wetL, double& wetR);
    double diffuse (int side, double x);
    void tankStep (double inL, double inR, double lengthScale, double decay, double damp, double& outL, double& outR);
    double tapeRecord (int side, double x, double drive);
    double loopSample (int loop, int pos, int side) const;
    double tapePlayback (int side, double x);

    double sampleRate = 48000.0;
    // Engine A's effects step at a fixed 48 kHz-equivalent clock (see process()),
    // so the buffer lengths below are 48 kHz sample counts at any host rate.
    double stepRateScale = 1.0;

    double noteRatioTarget = 1.0, noteRatioCurrent = 1.0;
    double tickAccum = 0.0;
    double prevOutL = 0.0, prevOutR = 0.0, currOutL = 0.0, currOutR = 0.0;
    juce::SmoothedValue<double> mixSmoothed;

    static constexpr int fdnLen[4] = { 1613, 2141, 2857, 3511 };
    static constexpr int fdnBufSize = 4096;
    std::vector<float> fdnBuf[4];
    int fdnIdx[4] = {};
    double fdnLp[4] = {};

    // Reverb and Shimmer input diffusion: four short allpasses per side (left, right) smear each
    // transient into a dense wash before it reaches the tank. That density is what a plate adds to a hall.
    static constexpr int diffLen[2][4] = { { 227, 171, 606, 443 }, { 239, 163, 590, 457 } };
    static constexpr int diffBufSize = 1024;
    std::vector<float> diffBuf[2][4];
    int diffIdx[2][4] = {};

    static constexpr int bufSize = 65536;
    std::vector<float> bufL, bufR;
    int writeIdx = 0;


    static constexpr int flangeSize = 4096;
    std::vector<float> flangeL, flangeR;
    int flangeIdx = 0;
    double flangePhase = 0.0;
    double crushHold[2] = {}, crushPhase = 0.0;

    int shimPhase = 0;
    double shimDcInL = 0.0, shimDcInR = 0.0, shimDcOutL = 0.0, shimDcOutR = 0.0;
    double lfoPhase = 0.0;
    double scEnv = 0.0, scAttack = 0.03, scRelease = 0.0008;
    double fuzzLowCut[2] = {}, fuzzTone[2] = {}, tremPhase = 0.0;

    // Microlooper: two loops [loop][side], one playing while the other records the next capture
    static constexpr int loopMax = 62400;   // 1.3 s
    static constexpr int loopPreRoll = 240; // captures start 5 ms before the threshold was crossed
    static constexpr int loopFade = 240;    // 5 ms fades at the loop's ends
    std::vector<float> loopBuf[2][2];
    int liveLoop = 0, loopLen[2] = { 1, 1 }, loopPos = 0, oldLoopPos = 0;
    int captureCount = -1, captureLen = 0; // captureCount is -1 when not capturing
    bool loopArmed = true, hasLoop = false;
    double loopEnv = 0.0, swapFade = 0.0;

    // 4 Track filter states, per side (left, right), and its wow and flutter LFOs
    double tapeEmph[2] = {}, tapeDeEmph[2] = {}, tapeTone1[2] = {}, tapeTone2[2] = {}, tapeBumpHi[2] = {}, tapeBumpLo[2] = {};
    double wowPhase = 0.0, wowPhase2 = 0.0, flutterPhase = 0.0;

    // Reverse: where each tap sits as a fraction of the gate, and its gain, per side (left, right)
    static constexpr int reverseTaps = 64;
    double reverseTapPos[2][reverseTaps] = {}, reverseTapGain[2][reverseTaps] = {};
    double reverseTone[2] = {};
};

//==============================================================================
class ObsolescenceEngineB
{
public:
    enum Effect { delay, reverb, distortion, duckedReverb, glitch, vintagePitch, pitchDelay, riser };
    enum ModShape { sine, triangle, square, randomSampleHold, rampUp, rampDown, chaosDrift, envelopeSwell };
    enum StereoMode { linked, inverted, offsetLR };
    enum DynTarget { modDepth, clockRate, feedback, mix };

    struct Params
    {
        bool bypassed;
        int effect;
        double param1, param2, mix;
        double clockSpeed; // 0.5, 1 or 2
        int modShape;
        int stereoMode;
        double modRate, modDepth; // modDepth is 0 when the mod is switched off
        double dynAmount;
        int dynTarget;
        double bpm;
    };

    void prepare (double sampleRate);
    void process (float* l, float* r, const float* sidechain, int numSamples, const Params&);

    // The left and right clock modulation (-1..1, after depth) at the end of the last
    // process() call, shown on the two LEDs beside the Engine B footswitch.
    double lastModL = 0.0, lastModR = 0.0;

private:
    double evalLfo (double phase, bool isRight, double envVal, const Params&);
    void reverbTail (double inL, double inR, double decaySeconds, double modL, double modR, double& outL, double& outR);
    double frequencyShift (int side, double x, double phase);

    double sampleRate = 48000.0;
    double srScale = 1.0; // sampleRate / 48000: the sample counts in this class assume 48 kHz
    juce::Random random;
    juce::SmoothedValue<double> mixSmoothed;

    double phaseL = 0.0, phaseR = 0.5, prevPhaseL = 0.0, prevPhaseR = 0.0;
    double shValL = 0.0, shValR = 0.0;
    double chaosL = 0.2, chaosR = -0.3;
    double scEnv = 0.0, scAttack = 0.04, scRelease = 0.0012;

    int bufSize = 0; // power of two, so indices wrap with & (bufSize - 1)
    std::vector<float> bufL, bufR;
    int writeIdx = 0;

    double distLowCut[2] = {}, distTone[2] = {};
    double pitchPhase = 0.0, pitchTone[2] = {};

    // Pitch Delay (shares the Delay's buffer and time glide)
    double shiftPhase = 0.0;
    double hilbertState[2][8][4] = {}; // [side][allpass section][x1, x2, y1, y2]
    double hilbertDelayed[2] = {};
    double shiftLowCut[2] = {}, shiftTone[2] = {};

    // Riser
    double riserPos = 0.0, riserGlide = 0.0;    // the rise knob, glided, and its 20 ms glide coefficient
    double riserIc1[2] = {}, riserIc2[2] = {};  // filter state per side
    double riserPhaseUp = 0.0, riserPhaseDown = 0.0; // the two detuned voices

    std::vector<float> delayL, delayR;
    int delayIdx = 0;
    double delayTime = 0.0;  // in samples, gliding towards the time knob 1 sets
    double delayGlide = 0.0; // one-pole coefficient for that glide
    double delayTone[2] = {};

    // Reverb early reflections: time on each side (ms), whether the tap reads the opposite input, and gain
    struct EarlyTap { double leftMs, rightMs; bool crossed; double gain; };
    static constexpr EarlyTap earlyTaps[8] = { { 7.3, 8.1, false, 0.62 },  { 11.9, 10.7, true, 0.55 },
                                               { 17.1, 18.6, false, 0.48 }, { 23.3, 21.9, true, 0.42 },
                                               { 31.7, 33.5, false, 0.36 }, { 41.9, 39.6, true, 0.30 },
                                               { 55.3, 58.2, false, 0.24 }, { 73.1, 79.4, true, 0.18 } };
    // Reverb tail line lengths in 48 kHz samples (31 to 68 ms), unrelated so their echoes don't line up
    static constexpr double tailLen[8] = { 1499, 1733, 1999, 2213, 2459, 2711, 2953, 3271 };
    std::vector<float> tailBuf[8];
    int tailIdx = 0;
    double tailDamp[8] = {};
    double tailDampCoeff = 0.0;

    // Ducked Reverb
    double duckEnv = 0.0, duckAttack = 0.0, duckRelease = 0.0;
    bool duckReleased = true; // the duck has let go since it last refreshed the tail
    int drainLeft = 0;        // samples left of draining the old tail

    // Glitch: the snippet being played [side], and where it is in it
    std::vector<float> glitchBuf[2];
    bool glitchActive = false, glitchReverse = false;
    int glitchSlotLeft = 0, glitchLen = 0, glitchRepeats = 0;
    double glitchPos = 0.0;
    double glitchLive = 1.0, glitchFade = 0.0; // the live sound's level, and its 3 ms fade coefficient
};

//==============================================================================
class ObsolescenceDynamics
{
public:
    struct Params
    {
        bool bypassed;
        bool expander; // false = compressor
        double threshold, ratio, attack, release, makeup;
        double sidechainSens;
    };

    void prepare (double sampleRate);
    void process (float* l, float* r, const float* scL, const float* scR, int numSamples, const Params&);

    // Deepest gain reduction (negative dB) in the last process() call, read for telemetry.
    double grDb = 0.0;

private:
    double sampleRate = 48000.0;
    double envDb = -60.0;
    juce::SmoothedValue<double> makeupLin;
};
