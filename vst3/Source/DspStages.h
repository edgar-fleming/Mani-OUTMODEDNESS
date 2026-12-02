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
    enum Effect { hallReverb, shimmerVerb, bbdChorus, tapeDelay, lofiCrunch, combResonator, spectralFreeze, springTank };
    enum DynTarget { clock, decay, tone, mix };

    struct Params
    {
        bool bypassed;
        int effect;
        double param1, param2, mix;
        double baseClock, portamento;
        double dynAmount;
        int dynTarget;
        bool freezeLatch;
        double bpm; // sets the Tape Delay time
    };

    void prepare (double sampleRate);
    void setNoteRatioTarget (double ratio) { noteRatioTarget = juce::jlimit (0.25, 4.0, ratio); }
    void process (float* l, float* r, const float* sidechain, int numSamples, const Params&);

private:
    void stepDsp (double inL, double inR, double p1, double p2, double effClock, const Params&, double& wetL, double& wetR);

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

    static constexpr int bufSize = 65536;
    std::vector<float> bufL, bufR;
    int writeIdx = 0;

    static constexpr int freezeLen = 16384;
    std::vector<float> freezeL, freezeR;
    int freezeWrite = 0, freezeRead = 0;

    static constexpr int combSize = 4096;
    std::vector<float> combL, combR;
    int combIdx = 0;
    double combLpL = 0.0, combLpR = 0.0;

    int shimPhase = 0;
    double shimDcInL = 0.0, shimDcInR = 0.0, shimDcOutL = 0.0, shimDcOutR = 0.0;
    double lfoPhase = 0.0;
    double scEnv = 0.0, scAttack = 0.03, scRelease = 0.0008;
    double lpStateL = 0.0, lpStateR = 0.0;
};

//==============================================================================
class ObsolescenceEngineB
{
public:
    enum Effect { dualDelay, granularCloud, phaserMatrix, flangerJet, clockCrush, freqShifter, formantFilter, reverseEcho };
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

    double sampleRate = 48000.0;
    double srScale = 1.0; // sampleRate / 48000: the sample counts in this class assume 48 kHz
    juce::Random random;
    juce::SmoothedValue<double> mixSmoothed;

    double phaseL = 0.0, phaseR = 0.5, prevPhaseL = 0.0, prevPhaseR = 0.0;
    double shValL = 0.0, shValR = 0.0;
    double chaosL = 0.2, chaosR = -0.3;
    double scEnv = 0.0, scAttack = 0.04, scRelease = 0.0012;

    int bufSize = 0; // power of two, so indices wrap with & (bufSize - 1)
    int maxDelay = 0; // 65536 samples at 48 kHz, scaled to the host rate; caps delay times
    std::vector<float> bufL, bufR;
    int writeIdx = 0;

    double holdCountL = 0.0, holdCountR = 0.0, holdValL = 0.0, holdValR = 0.0;
    double apL[6] = {}, apR[6] = {};
    double svfLowL = 0.0, svfBandL = 0.0, svfLowR = 0.0, svfBandR = 0.0;
    int revPosL = 0, revPosR = 0;
    double ringPhaseL = 0.0, ringPhaseR = 0.0;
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
