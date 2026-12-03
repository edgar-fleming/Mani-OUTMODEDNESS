#include "DspStages.h"

namespace
{
constexpr double twoPi = juce::MathConstants<double>::twoPi;
constexpr double pi = juce::MathConstants<double>::pi;

double fastTanh (double x)
{
    if (x > 3.5) return 1.0;
    if (x < -3.5) return -1.0;
    const auto x2 = x * x;
    return x * (27.0 + x2) / (27.0 + 9.0 * x2);
}

double dbToLin (double db) { return std::pow (10.0, db / 20.0); }
double linToDb (double lin) { return 20.0 * std::log10 (std::max (lin, 1.0e-6)); }

// The envelope followers' per-sample smoothing coefficients are tuned at 48 kHz.
// This returns the coefficient with the same time constant at another sample rate.
double coeffForRate (double coeffAt48k, double sampleRate)
{
    return 1.0 - std::pow (1.0 - coeffAt48k, (double) (48000.0 / sampleRate));
}

void resetBuffer (std::vector<float>& buffer, int size)
{
    buffer.assign ((size_t) size, 0.0);
}

// Linear-interpolated read `delay` samples behind the write head of a power-of-two delay line.
double readInterp (const std::vector<float>& buf, int writeIdx, double delay)
{
    const auto size = (int) buf.size();
    const auto i0 = (writeIdx - (int) delay + size) & (size - 1);
    const auto i1 = (i0 - 1 + size) & (size - 1);
    const auto frac = delay - std::floor (delay);
    return buf[(size_t) i0] * (1.0 - frac) + buf[(size_t) i1] * frac;
}

// Pitch shifting by delay line, used by Vintage Pitch and the Riser's detune. Two read heads sweep
// through `window` samples of the recent sound, half a window apart, crossfading in straight lines.
// The caller moves `phase` by (1 - ratio) / window each sample to shift by that ratio.
double pitchShiftedRead (const std::vector<float>& buf, int writeIdx, double phase, double window)
{
    const auto phaseB = std::fmod (phase + 0.5, 1.0);
    const auto gainA = 1.0 - std::abs (2.0 * phase - 1.0);
    const auto gainB = 1.0 - gainA;
    const auto dA = 2.0 + phase * window, dB = 2.0 + phaseB * window;
    return readInterp (buf, writeIdx, dA) * gainA + readInterp (buf, writeIdx, dB) * gainB;
}

// One-pole lowpass coefficient for a cutoff in Hz, at Engine A's 48 kHz step rate.
double onePoleAt48k (double hz)
{
    return 1.0 - std::exp (-twoPi * hz / 48000.0);
}

constexpr double smoothingSeconds = 0.02;
} // namespace

//==============================================================================
// 1. INPUT STAGE (analogue limiter + asymmetric soft clipper)
//==============================================================================
void ObsolescenceInputStage::prepare (double sampleRate)
{
    gain.reset (sampleRate, smoothingSeconds);
    env = 0.0;
    envAttack = coeffForRate (0.08, sampleRate);
    envRelease = coeffForRate (0.002, sampleRate);
}

void ObsolescenceInputStage::process (float* l, float* r, int numSamples, const Params& p)
{
    constexpr double ceiling = 0.78; // fixed, not a player control
    const auto railMultiplier = p.headroom18V ? 1.85 : 0.92;
    const auto driveGain = 1.0 + p.drive * 4.5;
    const auto ceil = ceiling * railMultiplier;
    const auto limThresh = ceil * 0.85;
    const auto bias = 0.04 * p.drive;
    const auto biasOffset = fastTanh (bias / ceil);
    const auto loudnessComp = 1.0 / (1.0 + p.drive * 0.45);

    gain.setTargetValue (p.gain);
    peakL = peakR = 0.0;
    limiting = clipped = false;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = gain.getNextValue();
        auto sl = l[i] * g;
        auto sr = r[i] * g;

        const auto absMax = std::max (std::abs (sl), std::abs (sr));
        env += (absMax - env) * (absMax > env ? envAttack : envRelease);

        const auto limGain = env > limThresh ? limThresh / (limThresh + (env - limThresh) * 0.72) : 1.0;
        if (limGain < 1.0)
            limiting = true;
        sl *= limGain * driveGain;
        sr *= limGain * driveGain;

        if (std::abs (sl) > ceil * 0.95 || std::abs (sr) > ceil * 0.95)
            clipped = true;

        const auto outL = juce::jlimit (-1.2, 1.2, (fastTanh ((sl + bias) / ceil) - biasOffset) * ceil * loudnessComp);
        const auto outR = juce::jlimit (-1.2, 1.2, (fastTanh ((sr + bias) / ceil) - biasOffset) * ceil * loudnessComp);

        l[i] = (float) (outL);
        r[i] = (float) (outR);
        peakL = std::max (peakL, std::abs (outL));
        peakR = std::max (peakR, std::abs (outR));
    }
}

//==============================================================================
// 2. ENGINE A (musical reclocking + 8 effects + portamento)
//==============================================================================
void ObsolescenceEngineA::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    // The effects below were written for one step per sample at 48 kHz. Stepping them
    // at 48 kHz-equivalent speed keeps every delay time, pitch and LFO rate the same
    // at 44.1-192 kHz without rescaling each constant.
    stepRateScale = (double) (48000.0 / sampleRate);

    mixSmoothed.reset (sampleRate, smoothingSeconds);
    scAttack = coeffForRate (0.03, sampleRate);
    scRelease = coeffForRate (0.0008, sampleRate);

    for (auto& b : fdnBuf)
        resetBuffer (b, fdnBufSize);
    for (auto& side : diffBuf)
        for (auto& b : side)
            resetBuffer (b, diffBufSize);
    for (auto& side : diffIdx)
        std::fill (std::begin (side), std::end (side), 0);
    resetBuffer (bufL, bufSize);
    resetBuffer (bufR, bufSize);
    resetBuffer (flangeL, flangeSize);
    for (auto& loop : loopBuf)
        for (auto& side : loop)
            resetBuffer (side, loopMax);
    resetBuffer (flangeR, flangeSize);

    // Reverse taps: one per slot across the gate, each nudged off its grid point so the echoes never
    // line up into a pitch, with random signs, and louder towards the end of the gate. The left and right
    // sides get different taps for width. A fixed seed so the reverb sounds the same on every load.
    juce::Random random (1984);
    for (int side = 0; side < 2; ++side)
    {
        double power = 0.0;
        for (int k = 0; k < reverseTaps; ++k)
        {
            const auto rise = (double) (k + 1) / reverseTaps;
            reverseTapPos[side][k] = ((double) k + 0.1 + 0.8 * random.nextDouble()) / reverseTaps;
            reverseTapGain[side][k] = rise * rise * (random.nextBool() ? 1.0 : -1.0);
            power += rise * rise * rise * rise;
        }
        for (auto& gain : reverseTapGain[side])
            gain /= std::sqrt (power); // the burst comes out about as loud as what went in
    }
    reverseTone[0] = reverseTone[1] = 0.0;

    std::fill (std::begin (fdnIdx), std::end (fdnIdx), 0);
    std::fill (std::begin (fdnLp), std::end (fdnLp), 0.0);
    writeIdx = flangeIdx = shimPhase = 0;
    tickAccum = lfoPhase = scEnv = 0.0;
    fuzzLowCut[0] = fuzzLowCut[1] = fuzzTone[0] = fuzzTone[1] = tremPhase = 0.0;
    liveLoop = loopPos = oldLoopPos = captureLen = 0;
    loopLen[0] = loopLen[1] = 1;
    captureCount = -1;
    loopArmed = true;
    hasLoop = false;
    loopEnv = swapFade = 0.0;
    crushHold[0] = crushHold[1] = crushPhase = flangePhase = 0.0;
    prevOutL = prevOutR = currOutL = currOutR = 0.0;
    shimDcInL = shimDcInR = shimDcOutL = shimDcOutR = 0.0;
    for (auto* state : { tapeEmph, tapeDeEmph, tapeTone1, tapeTone2, tapeBumpHi, tapeBumpLo })
        state[0] = state[1] = 0.0;
    wowPhase = wowPhase2 = flutterPhase = 0.0;
    noteRatioCurrent = noteRatioTarget;
}

// Four Schroeder allpasses in series: they pass every frequency at full level but scatter it in time.
double ObsolescenceEngineA::diffuse (int side, double x)
{
    for (int s = 0; s < 4; ++s)
    {
        const auto g = s < 2 ? 0.75 : 0.625;
        auto& idx = diffIdx[side][s];
        const auto delayed = (double) diffBuf[side][s][(size_t) idx];
        const auto w = x + g * delayed;
        diffBuf[side][s][(size_t) idx] = (float) w;
        idx = (idx + 1) % diffLen[side][s];
        x = delayed - g * w;
    }
    return x;
}

// 4 Track record side. Tape saturates its highs first, so the highs are boosted before the
// saturation and cut back after it (pre- and de-emphasis around 2 kHz). The small offset inside
// the tanh makes it asymmetric, which adds the even harmonics that sound warm.
double ObsolescenceEngineA::tapeRecord (int side, double x, double drive)
{
    constexpr double emphasis = 1.5; // highs up by 2.5x (+8 dB) before the tape
    constexpr double bias = 0.15;
    const auto emphCoeff = onePoleAt48k (2000.0);

    tapeEmph[side] += (x - tapeEmph[side]) * emphCoeff;
    const auto boosted = x + emphasis * (x - tapeEmph[side]);
    const auto saturated = (fastTanh (boosted * drive + bias) - fastTanh (bias)) / (1.0 + (drive - 1.0) * 0.35);

    // The de-emphasis corner sits lower (2 kHz / 2.5 = 800 Hz) so it is the exact inverse of the
    // boost: below the saturation point the tape is flat.
    tapeDeEmph[side] += (saturated - tapeDeEmph[side]) * onePoleAt48k (2000.0 / (1.0 + emphasis));
    return tapeDeEmph[side] + (saturated - tapeDeEmph[side]) / (1.0 + emphasis);
}

// 4 Track playback side: cassette bandwidth (two lowpasses near 11 kHz) and the head bump,
// a gentle lift around 90 Hz.
double ObsolescenceEngineA::tapePlayback (int side, double x)
{
    const auto bandwidth = onePoleAt48k (11000.0);
    tapeTone1[side] += (x - tapeTone1[side]) * bandwidth;
    tapeTone2[side] += (tapeTone1[side] - tapeTone2[side]) * bandwidth;

    tapeBumpHi[side] += (x - tapeBumpHi[side]) * onePoleAt48k (140.0);
    tapeBumpLo[side] += (x - tapeBumpLo[side]) * onePoleAt48k (60.0);
    return tapeTone2[side] + (tapeBumpHi[side] - tapeBumpLo[side]) * 0.5;
}

// One sample of a Microlooper loop, faded in and out over 5 ms at its ends so the seam doesn't click.
double ObsolescenceEngineA::loopSample (int loop, int pos, int side) const
{
    const auto len = loopLen[loop];
    const auto edge = std::min ({ 1.0, (double) pos / loopFade, (double) (len - pos) / loopFade });
    return loopBuf[loop][side][(size_t) pos] * edge;
}

// One step of the four-line reverb tank, shared by Reverb, Shimmer and the room in Chorus + Reverb.
// lengthScale shortens the lines (smaller space).
void ObsolescenceEngineA::tankStep (double inL, double inR, double lengthScale, double decay, double damp,
                                    double& outL, double& outR)
{
    double taps[4];
    for (int c = 0; c < 4; ++c)
    {
        fdnLp[c] += (fdnBuf[c][(size_t) fdnIdx[c]] - fdnLp[c]) * (1.0 - damp * 0.85);
        taps[c] = fdnLp[c];
    }

    // 4x4 Hadamard mixing matrix
    const double mixed[4] = { (taps[0] + taps[1] + taps[2] + taps[3]) * 0.5,
                             (taps[0] - taps[1] + taps[2] - taps[3]) * 0.5,
                             (taps[0] + taps[1] - taps[2] - taps[3]) * 0.5,
                             (taps[0] - taps[1] - taps[2] + taps[3]) * 0.5 };

    for (int c = 0; c < 4; ++c)
    {
        const auto len = (int) ((double) fdnLen[c] * lengthScale);
        const auto inp = c % 2 == 0 ? inL : inR;
        fdnBuf[c][(size_t) fdnIdx[c]] = (float) (fastTanh (mixed[c] * decay + inp * 0.48));
        fdnIdx[c] = (fdnIdx[c] + 1) % len;
    }

    outL = (taps[0] + taps[2]) * 0.55;
    outR = (taps[1] + taps[3]) * 0.55;
}

void ObsolescenceEngineA::stepDsp (double inL, double inR, double p1, double p2,
                                   const Params& p, double& wetL, double& wetR)
{
    wetL = wetR = 0.0;
    const auto eff = p.effect;

    if (eff == reverb || eff == shimmer)
    {
        const auto isShimmer = eff == shimmer;
        const auto tankInL = diffuse (0, inL);
        const auto tankInR = diffuse (1, inR);
        // The top few percent of DECAY passes unity, so the tank sustains forever and blooms into
        // a drone; the tanh in the write below keeps it from growing past full level.
        const auto decayAmt = 0.52 + p1 * 0.50;
        const auto damp = 0.15 + p2 * 0.72;

        // Shimmer: octave-up pitch shift (two crossfaded read heads) fed back into the tank
        double shimL = 0.0, shimR = 0.0;
        if (isShimmer)
        {
            constexpr int win = 2048;
            shimPhase = (shimPhase + 1) % win;
            const auto pA = shimPhase;
            const auto pB = (shimPhase + win / 2) % win;
            const auto wA = 0.5 - 0.5 * std::cos (twoPi * (double) pA / win);
            const auto wB = 0.5 - 0.5 * std::cos (twoPi * (double) pB / win);
            // Each head's distance behind the write head shrinks by one per step, so it reads at
            // double speed: an octave up. (A distance of pA would grow as fast as the write head
            // moves, so the heads would stand still and feed a held sample back instead.)
            const auto idxA = (size_t) ((writeIdx - (win - pA) + bufSize) & (bufSize - 1));
            const auto idxB = (size_t) ((writeIdx - (win - pB) + bufSize) & (bufSize - 1));
            const auto rawL = (bufL[idxA] * wA + bufL[idxB] * wB) * p2 * 0.65;
            const auto rawR = (bufR[idxA] * wA + bufR[idxB] * wB) * p2 * 0.65;

            // Once the shimmer sustains, a DC offset in this feedback path grows until the tank
            // sticks at one side and chokes. This one-pole DC blocker (about 40 Hz) keeps it centred.
            shimL = rawL - shimDcInL + 0.995 * shimDcOutL;
            shimR = rawR - shimDcInR + 0.995 * shimDcOutR;
            shimDcInL = rawL;
            shimDcInR = rawR;
            shimDcOutL = shimL;
            shimDcOutR = shimR;
        }

        tankStep (tankInL + shimL, tankInR + shimR, 1.0, decayAmt, damp, wetL, wetR);

        // Feed the shimmer buffer
        bufL[(size_t) writeIdx] = (float) (wetL + inL * 0.35);
        bufR[(size_t) writeIdx] = (float) (wetR + inR * 0.35);
        writeIdx = (writeIdx + 1) & (bufSize - 1);
    }
    else if (eff == chorusReverb)
    {
        // Chorus: knob 1 turns rate and depth up together, from a slow, gentle widening
        // (0.25 Hz, 1 ms) to a deep warble (3 Hz, 6 ms).
        lfoPhase += (0.25 + p1 * 2.75) / 48000.0;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const auto lfoL = std::sin (lfoPhase * twoPi);
        const auto lfoR = std::cos (lfoPhase * twoPi);
        constexpr double baseDelay = 280.0;
        const auto modDepth = 48.0 + p1 * 240.0;

        const auto dL = baseDelay + (lfoL * 0.5 + 0.5) * modDepth;
        const auto dR = baseDelay + (lfoR * 0.5 + 0.5) * modDepth;

        const auto chorusL = readInterp (bufL, writeIdx, dL);
        const auto chorusR = readInterp (bufR, writeIdx, dR);

        bufL[(size_t) writeIdx] = (float) (fastTanh (inL + chorusR * 0.22));
        bufR[(size_t) writeIdx] = (float) (fastTanh (inR + chorusL * 0.22));
        writeIdx = (writeIdx + 1) & (bufSize - 1);

        // Room reverb after the chorus: the reverb tank at 40% length (13-29 ms lines), with a short,
        // fixed decay and darker damping. Knob 2 sets how much of it you hear.
        double roomL, roomR;
        tankStep (diffuse (0, chorusL), diffuse (1, chorusR), 0.4, 0.62, 0.45, roomL, roomR);
        wetL = chorusL + roomL * p2 * 1.4;
        wetR = chorusR + roomR * p2 * 1.4;
    }
    else if (eff == fourTrack)
    {
        // A cassette 4-track channel: record through saturating tape, play back through a wobbling
        // transport. Knob 1 drives the tape, from warm (1x) to crushed (8x, about +18 dB).
        const auto drive = 1.0 + p1 * 7.0;
        bufL[(size_t) writeIdx] = (float) tapeRecord (0, inL, drive);
        bufR[(size_t) writeIdx] = (float) tapeRecord (1, inR, drive);

        // Knob 2 sets wow and flutter: two slow, unrelated wows (0.55 and 0.23 Hz) so the drift never
        // repeats exactly, plus a 6.5 Hz flutter. At full, the pitch swings by roughly half a semitone.
        wowPhase = std::fmod (wowPhase + 0.55 / 48000.0, 1.0);
        wowPhase2 = std::fmod (wowPhase2 + 0.23 / 48000.0, 1.0);
        flutterPhase = std::fmod (flutterPhase + 6.5 / 48000.0, 1.0);
        // The wobble only ever lengthens the delay, from 1 sample: Engine A keeps some dry signal even at
        // full mix, and a fixed delay against it would comb-filter the tone. With Wow at zero the tape
        // lines up with the dry signal.
        const auto wow = (1.0 + 0.7 * std::sin (wowPhase * twoPi) + 0.3 * std::sin (wowPhase2 * twoPi)) * std::pow (p2, 1.5) * 120.0;
        const auto flutter = (1.0 + std::sin (flutterPhase * twoPi)) * p2 * 6.0;
        const auto delay = 1.0 + wow + flutter;

        wetL = tapePlayback (0, readInterp (bufL, writeIdx, delay));
        wetR = tapePlayback (1, readInterp (bufR, writeIdx, delay));
        writeIdx = (writeIdx + 1) & (bufSize - 1);
    }
    else if (eff == reverse)
    {
        // An 80s reverse-gate reverb: a burst of echoes that grows louder across the gate time and then
        // stops dead, so every note swells in backwards. Knob 1 sets the gate, 120 ms to 1 s.
        const auto gate = 5760.0 + p1 * 42240.0;
        double sumL = 0.0, sumR = 0.0;
        for (int k = 0; k < reverseTaps; ++k)
        {
            sumL += readInterp (bufL, writeIdx, gate * reverseTapPos[0][k]) * reverseTapGain[0][k];
            sumR += readInterp (bufR, writeIdx, gate * reverseTapPos[1][k]) * reverseTapGain[1][k];
        }
        // The units of the day stopped at about 10 kHz; this keeps the burst from sounding brittle.
        const auto tone = onePoleAt48k (7000.0);
        reverseTone[0] += (sumL - reverseTone[0]) * tone;
        reverseTone[1] += (sumR - reverseTone[1]) * tone;
        wetL = reverseTone[0];
        wetR = reverseTone[1];

        // Knob 2 feeds the burst back in, so swells pile up into a wash. The taps boost some frequencies
        // above unity, so past 0.3 (measured) the long gates hang on forever instead of fading.
        const auto fb = p2 * 0.3;
        bufL[(size_t) writeIdx] = (float) fastTanh (inL + wetL * fb);
        bufR[(size_t) writeIdx] = (float) fastTanh (inR + wetR * fb);
        writeIdx = (writeIdx + 1) & (bufSize - 1);
    }
    else if (eff == bitcrushFlanger)
    {
        // Bitcrush, then flange the crushed sound. Knob 1 crushes: from 12 bits at the full 48 kHz down to
        // 2 bits held for 24 steps (2 kHz), so the low sample rate adds its own aliasing whine.
        const auto levels = std::pow (2.0, 12.0 - p1 * 10.0);
        const auto holdSteps = 1.0 + p1 * p1 * 23.0;
        crushPhase += 1.0 / holdSteps;
        if (crushPhase >= 1.0)
        {
            crushPhase -= std::floor (crushPhase);
            crushHold[0] = std::round (inL * levels) / levels;
            crushHold[1] = std::round (inR * levels) / levels;
        }

        // Knob 2 takes the flanger from subtle to madness: the sweep widens (0.2 to 2.5 ms), speeds up
        // (0.12 to 1 Hz) and the feedback climbs to 0.9 for the ringing jet sound. The right side sweeps
        // a quarter cycle behind the left for width.
        flangePhase = std::fmod (flangePhase + (0.12 + p2 * 0.9) / 48000.0, 1.0);
        const auto sweep = 8.0 + p2 * 112.0;
        const auto fb = p2 * 0.9;
        const auto delayL = 1.0 + sweep * (0.5 + 0.5 * std::sin (flangePhase * twoPi));
        const auto delayR = 1.0 + sweep * (0.5 + 0.5 * std::sin ((flangePhase + 0.25) * twoPi));
        const auto flangedL = readInterp (flangeL, flangeIdx, delayL);
        const auto flangedR = readInterp (flangeR, flangeIdx, delayR);
        const auto fedL = fastTanh (crushHold[0] + flangedL * fb);
        const auto fedR = fastTanh (crushHold[1] + flangedR * fb);
        flangeL[(size_t) flangeIdx] = (float) fedL;
        flangeR[(size_t) flangeIdx] = (float) fedR;
        flangeIdx = (flangeIdx + 1) & (flangeSize - 1);

        // Equal parts of the feedback point and the delayed copy: that cuts full-depth notches at any
        // feedback, while the feedback raises ringing peaks between them. The level keeps the average
        // loudness steady as those peaks grow (average power gain of this filter is 2 / (1 - fb)).
        const auto level = std::sqrt ((1.0 - fb) / 2.0);
        wetL = (fedL + flangedL) * level;
        wetR = (fedR + flangedR) * level;
    }
    else if (eff == fuzzTremolo)
    {
        // Fuzz: cut the lows first so the fuzz stays tight, then a lot of gain into clipping. The offset
        // inside the tanh clips one side of the wave sooner, for the ragged, sputtery edge of an old fuzz.
        // Knob 1 sets the gain, x4 to x120 (+12 to +42 dB).
        const auto gain = 4.0 * std::pow (30.0, p1);
        constexpr double bias = 0.3;
        const auto lowCut = onePoleAt48k (120.0);
        const auto fizzCut = onePoleAt48k (4000.0); // tames the fizz the clipping adds
        double fuzzed[2];
        const double in[2] = { inL, inR };
        for (int side = 0; side < 2; ++side)
        {
            fuzzLowCut[side] += (in[side] - fuzzLowCut[side]) * lowCut;
            const auto clipped = fastTanh ((in[side] - fuzzLowCut[side]) * gain + bias) - fastTanh (bias);
            fuzzTone[side] += (clipped - fuzzTone[side]) * fizzCut;
            fuzzed[side] = fuzzTone[side] * 0.35; // clipped to full scale is far louder than what went in
        }

        // Tremolo after the fuzz, so it chops the sustain. Knob 2 at zero is off; turning it up brings the
        // depth in over the first quarter and speeds it up from 1.5 to 12 Hz.
        tremPhase = std::fmod (tremPhase + (1.5 + p2 * 10.5) / 48000.0, 1.0);
        const auto depth = std::min (1.0, p2 * 4.0) * 0.9;
        const auto gainNow = 1.0 - depth * (0.5 + 0.5 * std::sin (tremPhase * twoPi));
        wetL = fuzzed[0] * gainNow;
        wetR = fuzzed[1] * gainNow;
    }
    else if (eff == microlooper)
    {
        // Everything played goes into the history buffer, so a capture can start a little before the
        // note crossed the threshold and keep its attack.
        bufL[(size_t) writeIdx] = (float) inL;
        bufR[(size_t) writeIdx] = (float) inR;
        writeIdx = (writeIdx + 1) & (bufSize - 1);

        // Knob 1 is the threshold, -48 to -6 dB. A note louder than it starts a capture; the level has
        // to drop 6 dB below it again before the next note can, so one note captures once.
        const auto threshold = juce::Decibels::decibelsToGain (-48.0 + p1 * 42.0);
        loopEnv = std::max (std::max (std::abs (inL), std::abs (inR)), loopEnv * 0.9996); // ~50 ms release
        if (! loopArmed && loopEnv < threshold * 0.5)
            loopArmed = true;
        if (loopArmed && captureCount < 0 && swapFade == 0.0 && loopEnv > threshold)
        {
            loopArmed = false;
            captureCount = 0;
            // Knob 2 sets the length of the next capture, 80 ms to 1.3 s.
            captureLen = (int) (3840.0 + p2 * 58560.0);
        }

        // A capture fills the loop that isn't playing, copying from the history 5 ms behind the write head.
        // The playing loop carries on until the new one is complete.
        if (captureCount >= 0)
        {
            const auto from = (size_t) ((writeIdx - loopPreRoll + bufSize) & (bufSize - 1));
            loopBuf[1 - liveLoop][0][(size_t) captureCount] = bufL[from];
            loopBuf[1 - liveLoop][1][(size_t) captureCount] = bufR[from];
            if (++captureCount == captureLen)
            {
                // Swap: the old loop fades out over 10 ms from where it was while the new one starts.
                oldLoopPos = loopPos;
                swapFade = hasLoop ? 1.0 : 0.0;
                liveLoop = 1 - liveLoop;
                loopLen[liveLoop] = captureLen;
                loopPos = 0;
                captureCount = -1;
                hasLoop = true;
            }
        }

        if (hasLoop)
        {
            wetL = loopSample (liveLoop, loopPos, 0);
            wetR = loopSample (liveLoop, loopPos, 1);
            loopPos = (loopPos + 1) % loopLen[liveLoop];
            if (swapFade > 0.0)
            {
                wetL += loopSample (1 - liveLoop, oldLoopPos, 0) * swapFade;
                wetR += loopSample (1 - liveLoop, oldLoopPos, 1) * swapFade;
                oldLoopPos = (oldLoopPos + 1) % loopLen[1 - liveLoop];
                swapFade = std::max (0.0, swapFade - 1.0 / 480.0);
            }
        }
    }
}

void ObsolescenceEngineA::process (float* l, float* r, const float* sidechain, int numSamples, const Params& p)
{
    mixSmoothed.setTargetValue (p.mix);

    if (p.bypassed)
    {
        mixSmoothed.skip (numSamples);
        return; // in place, so the input is already the output
    }

    const auto portaSeconds = (4.0 + p.portamento * 750.0) / 1000.0;
    const auto portaCoeff = 1.0 - std::exp (-1.0 / ((double) sampleRate * portaSeconds));

    for (int i = 0; i < numSamples; ++i)
    {
        const auto scAbs = std::abs (sidechain[i]);
        scEnv += (scAbs - scEnv) * (scAbs > scEnv ? scAttack : scRelease);
        const auto dynVal = juce::jlimit (0.0, 1.0, scEnv * 3.0) * p.dynAmount;

        noteRatioCurrent += (noteRatioTarget - noteRatioCurrent) * portaCoeff;

        auto p1 = p.param1;
        auto p2 = p.param2;
        auto effMix = mixSmoothed.getNextValue();
        auto effClock = p.baseClock * noteRatioCurrent;

        switch (p.dynTarget)
        {
            case clock: effClock *= 1.0 + dynVal * 0.75; break;
            case decay: p1 = juce::jlimit (0.02, 0.98, p1 + dynVal * 0.6); break;
            case tone:  p2 = juce::jlimit (0.02, 0.98, p2 + dynVal * 0.6); break;
            case mix:   effMix = juce::jlimit (0.0, 1.0, effMix + dynVal * 0.65); break;
            default: break;
        }

        const auto stepRate = juce::jlimit (0.125, 3.5, effClock);

        tickAccum += stepRate * stepRateScale;
        while (tickAccum >= 1.0)
        {
            tickAccum -= 1.0;
            prevOutL = currOutL;
            prevOutR = currOutR;
            stepDsp (l[i], r[i], p1, p2, p, currOutL, currOutR);
        }

        // Blend crunchy sample-and-hold (slow clock) with smooth interpolation
        const auto interpAmt = juce::jlimit (0.08, 1.0, (stepRate - 0.25) / 0.6);
        const auto linL = prevOutL + (currOutL - prevOutL) * tickAccum;
        const auto linR = prevOutR + (currOutR - prevOutR) * tickAccum;
        const auto wetL = currOutL * (1.0 - interpAmt) + linL * interpAmt;
        const auto wetR = currOutR * (1.0 - interpAmt) + linR * interpAmt;

        l[i] = (float) (l[i] * (1.0 - effMix * 0.65) + wetL * effMix);
        r[i] = (float) (r[i] * (1.0 - effMix * 0.65) + wetR * effMix);
    }

}

//==============================================================================
// 3. ENGINE B (stereo clock modulation, 8 shapes, 0.5x/1x/2x, 8 effects)
//==============================================================================
void ObsolescenceEngineB::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    srScale = (double) (sampleRate / 48000.0);

    mixSmoothed.reset (sampleRate, smoothingSeconds);
    scAttack = coeffForRate (0.04, sampleRate);
    scRelease = coeffForRate (0.0012, sampleRate);

    // The history buffer is 65536 samples at 48 kHz (1.37 s), scaled to the sample rate: room for the
    // Glitch's 600 ms snippets with plenty to spare.
    bufSize = (int) juce::nextPowerOfTwo ((int) (65536.0 * srScale));
    resetBuffer (bufL, bufSize);
    resetBuffer (bufR, bufSize);

    // The Delay has its own buffer, long enough for 2.7 s at this sample rate.
    const auto delaySize = (int) juce::nextPowerOfTwo ((int) (2.7 * sampleRate) + 2);
    resetBuffer (delayL, delaySize);
    resetBuffer (delayR, delaySize);
    delayIdx = 0;
    delayTime = 0.0;
    delayTone[0] = delayTone[1] = 0.0;
    delayGlide = 1.0 - std::exp (-1.0 / (0.08 * sampleRate));

    for (auto& line : tailBuf)
        resetBuffer (line, (int) juce::nextPowerOfTwo ((int) (3300.0 * srScale) + 64));
    std::fill (std::begin (tailDamp), std::end (tailDamp), 0.0);
    tailIdx = 0;
    tailDampCoeff = 1.0 - std::exp (-twoPi * 7000.0 / sampleRate); // highs fade faster than lows, as in a room

    duckEnv = 0.0;
    duckReleased = true;
    drainLeft = 0;
    duckAttack = 1.0 - std::exp (-1.0 / (0.005 * sampleRate));
    duckRelease = 1.0 - std::exp (-1.0 / (0.3 * sampleRate));

    writeIdx = 0;
    riserPos = riserPhaseUp = riserPhaseDown = 0.0;
    riserIc1[0] = riserIc1[1] = riserIc2[0] = riserIc2[1] = 0.0;
    riserGlide = 1.0 - std::exp (-1.0 / (0.02 * sampleRate));
    phaseL = prevPhaseL = prevPhaseR = 0.0;
    phaseR = 0.5;
    shValL = shValR = scEnv = 0.0;
    chaosL = 0.2;
    chaosR = -0.3;
    resetBuffer (glitchBuf[0], (int) (0.6 * sampleRate) + 1);
    resetBuffer (glitchBuf[1], (int) (0.6 * sampleRate) + 1);
    glitchActive = false;
    glitchSlotLeft = glitchLen = glitchRepeats = 0;
    glitchPos = 0.0;
    glitchLive = 1.0;
    glitchFade = 1.0 - std::exp (-1.0 / (0.003 * sampleRate));
    distLowCut[0] = distLowCut[1] = distTone[0] = distTone[1] = 0.0;
    shiftPhase = 0.0;
    std::fill (&hilbertState[0][0][0], &hilbertState[0][0][0] + 2 * 8 * 4, 0.0);
    hilbertDelayed[0] = hilbertDelayed[1] = 0.0;
    shiftLowCut[0] = shiftLowCut[1] = shiftTone[0] = shiftTone[1] = 0.0;
    pitchPhase = pitchTone[0] = pitchTone[1] = 0.0;
}

double ObsolescenceEngineB::evalLfo (double phase, bool isRight, double envVal, const Params& p)
{
    switch (p.modShape)
    {
        case sine:     return std::sin (phase * twoPi);
        case triangle: return phase < 0.5 ? phase * 4.0 - 1.0 : 3.0 - phase * 4.0;
        case square:   return phase < 0.5 ? 1.0 : -1.0;
        case randomSampleHold:
        {
            auto& held = isRight ? shValR : shValL;
            if (phase < (isRight ? prevPhaseR : prevPhaseL)) // the phase wrapped: pick a new value
                held = (double) random.nextFloat() * 2.0 - 1.0;
            return held;
        }
        case rampUp:   return phase * 2.0 - 1.0;
        case rampDown: return 1.0 - phase * 2.0;
        case chaosDrift:
        {
            auto& chaos = isRight ? chaosR : chaosL;
            const auto drift = isRight ? std::sin (phase * twoPi) : std::cos (phase * twoPi);
            chaos = juce::jlimit (-1.0, 1.0, chaos * 0.9992 + ((double) random.nextFloat() - 0.5) * 0.045 + drift * 0.004);
            return chaos;
        }
        default: // envelope swell
        {
            const auto sign = isRight && p.stereoMode == inverted ? -1.0 : 1.0;
            return juce::jlimit (-1.0, 1.0, envVal * 2.2 - 0.2) * sign;
        }
    }
}

// Reverb tail: eight delay lines mixed into each other every pass (an 8x8 Hadamard matrix, done
// as three butterfly stages), each losing a little top end and level per pass. Left feeds the even
// lines and right the odd ones, and they come out the same way, so the tail stays true stereo.
// Engine B's LFO stretches the lines very slightly, which keeps the tail from ringing metallic.
void ObsolescenceEngineB::reverbTail (double inL, double inR, double decaySeconds, double modL, double modR,
                                      double& outL, double& outR)
{
    double lines[8];
    const auto size = (int) tailBuf[0].size();
    for (int c = 0; c < 8; ++c)
    {
        const auto wobble = (c % 2 == 0 ? modL : modR) * (c < 4 ? 6.0 : -6.0) * srScale;
        const auto length = tailLen[c] * srScale + wobble;
        const auto raw = readInterp (tailBuf[c], tailIdx, length);
        tailDamp[c] += (raw - tailDamp[c]) * tailDampCoeff;
        // Per-pass gain for a 60 dB fall in decaySeconds, given this line's length.
        lines[c] = tailDamp[c] * std::pow (10.0, -3.0 * length / (decaySeconds * sampleRate));
    }

    outL = (lines[0] + lines[2] + lines[4] + lines[6]) * 0.5;
    outR = (lines[1] + lines[3] + lines[5] + lines[7]) * 0.5;

    for (int span = 1; span < 8; span *= 2)
        for (int i = 0; i < 8; i += span * 2)
            for (int j = i; j < i + span; ++j)
            {
                const auto a = lines[j], b = lines[j + span];
                lines[j] = a + b;
                lines[j + span] = a - b;
            }

    for (int c = 0; c < 8; ++c)
        tailBuf[c][(size_t) tailIdx] = (float) (lines[c] * (1.0 / std::sqrt (8.0)) + (c % 2 == 0 ? inL : inR) * 0.5);
    tailIdx = (tailIdx + 1) & (size - 1);
}

// Pitch Delay's frequency shifter: two chains of allpass filters whose outputs stay 90 degrees apart
// across the audio band (a Hilbert transformer; coefficients by Olli Niemitalo). Multiplying the pair by
// a cosine and sine at the shift frequency and adding keeps only one shifted copy, moved up or down.
double ObsolescenceEngineB::frequencyShift (int side, double x, double phase)
{
    static constexpr double coeffs[8] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737,     // chain A
                                          0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 }; // chain B
    double chain[2] = { x, x };
    for (int k = 0; k < 8; ++k)
    {
        auto& s = hilbertState[side][k]; // x[n-1], x[n-2], y[n-1], y[n-2]
        auto& v = chain[k / 4];
        const auto a2 = coeffs[k] * coeffs[k];
        const auto y = a2 * (v + s[3]) - s[1];
        s[1] = s[0]; s[0] = v;
        s[3] = s[2]; s[2] = y;
        v = y;
    }
    // Chain B runs one sample behind chain A.
    const auto inPhase = chain[0];
    const auto quadrature = hilbertDelayed[side];
    hilbertDelayed[side] = chain[1];
    return inPhase * std::cos (phase * twoPi) + quadrature * std::sin (phase * twoPi); // chain B lags, hence the +
}

void ObsolescenceEngineB::process (float* l, float* r, const float* sidechain, int numSamples, const Params& p)
{
    mixSmoothed.setTargetValue (p.mix);

    if (p.bypassed)
    {
        mixSmoothed.skip (numSamples);
        return;
    }

    const auto mask = bufSize - 1;
    const auto beatSeconds = 60.0 / juce::jlimit (20.0, 300.0, p.bpm);
    const auto speed = p.clockSpeed;
    const auto sr = (double) sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto inL = l[i];
        const auto inR = r[i];

        const auto scAbs = std::abs (sidechain[i]);
        scEnv += (scAbs - scEnv) * (scAbs > scEnv ? scAttack : scRelease);
        const auto dynVal = juce::jlimit (0.0, 1.0, scEnv * 3.0) * p.dynAmount;

        auto effModDepth = p.modDepth;
        auto effModRate = p.modRate;
        auto effFeedback = p.param2;
        auto effMix = mixSmoothed.getNextValue();

        switch (p.dynTarget)
        {
            case modDepth:  effModDepth = juce::jlimit (0.0, 1.0, effModDepth + dynVal * 0.75); break;
            case clockRate: effModRate = juce::jlimit (0.0, 1.0, effModRate + dynVal * 0.75); break;
            case feedback:  effFeedback = juce::jlimit (0.0, 1.0, effFeedback + dynVal * 0.7); break;
            case mix:       effMix = juce::jlimit (0.0, 1.0, effMix + dynVal * 0.7); break;
            default: break;
        }

        const auto lfoHz = 0.08 + effModRate * effModRate * 11.0;
        const auto incL = lfoHz / sr;
        const auto incR = p.stereoMode == offsetLR ? lfoHz * 1.27 / sr : incL;

        prevPhaseL = phaseL;
        prevPhaseR = phaseR;
        phaseL = std::fmod (phaseL + incL, 1.0);
        if (p.stereoMode == linked)        phaseR = phaseL;
        else if (p.stereoMode == inverted) phaseR = std::fmod (phaseL + 0.5, 1.0);
        else                               phaseR = std::fmod (phaseR + incR, 1.0);

        const auto modL = evalLfo (phaseL, false, scEnv, p) * effModDepth;
        const auto modR = evalLfo (phaseR, true, scEnv, p) * effModDepth;
        lastModL = modL;
        lastModR = modR;

        double wetL = 0.0, wetR = 0.0;

        switch (p.effect)
        {
            case delay:
            {
                // Knob 1 picks a note value of the tempo (tap tempo, MIDI clock or the BPM), from a 1/16 up to
                // a half note, capped at 2.7 s. The 0.5x/2x clock switch doubles or halves it.
                static constexpr double beats[] = { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0 };
                const auto beat = beats[juce::jlimit (0, 7, (int) (p.param1 * 8.0))];
                const auto target = std::min (beatSeconds * beat / speed, 2.7) * sr;

                // Glide to a new time over about 80 ms instead of jumping, which would click.
                delayTime += (target - delayTime) * delayGlide;
                const auto dL = std::max (1.0, delayTime + modL * 240.0 * srScale);
                const auto dR = std::max (1.0, delayTime + modR * 240.0 * srScale);
                wetL = readInterp (delayL, delayIdx, dL);
                wetR = readInterp (delayR, delayIdx, dR);

                // Each repeat loses a little top end, as on most pedal delays, so long feedback trails soften
                // instead of turning harsh. Above about 91% the repeats run away; the tanh holds them.
                const auto tone = 1.0 - std::exp (-twoPi * 7000.0 / sr);
                delayTone[0] += (wetL - delayTone[0]) * tone;
                delayTone[1] += (wetR - delayTone[1]) * tone;
                const auto fb = effFeedback * 1.1;
                delayL[(size_t) delayIdx] = (float) fastTanh (inL + delayTone[0] * fb);
                delayR[(size_t) delayIdx] = (float) fastTanh (inR + delayTone[1] * fb);
                delayIdx = (delayIdx + 1) & ((int) delayL.size() - 1);
                break;
            }
            case reverb:
            {
                // True stereo: the left and right inputs stay separate all the way through, so a sound
                // panned left reverberates from the left first instead of from a mono sum.
                bufL[(size_t) writeIdx] = inL;
                bufR[(size_t) writeIdx] = inR;

                // Early reflections: eight taps per side, 7 to 80 ms, alternating between this side's
                // input and the other's, each one quieter than the last.
                double earlyL = 0.0, earlyR = 0.0;
                for (const auto& tap : earlyTaps)
                {
                    const auto dL = (int) (tap.leftMs * 0.001 * sr), dR = (int) (tap.rightMs * 0.001 * sr);
                    const auto& fromL = tap.crossed ? bufR : bufL;
                    const auto& fromR = tap.crossed ? bufL : bufR;
                    earlyL += fromL[(size_t) ((writeIdx - dL + bufSize) & mask)] * tap.gain;
                    earlyR += fromR[(size_t) ((writeIdx - dR + bufSize) & mask)] * tap.gain;
                }

                // Knob 2 sets how long the tail lasts, 0.5 to 10 s to die away by 60 dB.
                const auto decaySeconds = 0.5 * std::pow (20.0, effFeedback);
                double tailL = 0.0, tailR = 0.0;
                reverbTail (earlyL, earlyR, decaySeconds, modL, modR, tailL, tailR);

                // Knob 1 blends from only the early reflections to only the tail, at even loudness.
                const auto blend = p.param1 * pi * 0.5;
                wetL = earlyL * std::cos (blend) + tailL * std::sin (blend);
                wetR = earlyR * std::cos (blend) + tailR * std::sin (blend);
                break;
            }
            case distortion:
            {
                // Knob 1 drives it: x2 to x100 (+6 to +40 dB). The lows are cut first so it stays tight.
                const auto drive = 2.0 * std::pow (50.0, p.param1);
                const auto lowCut = 1.0 - std::exp (-twoPi * 80.0 / sr);
                const auto tone = 1.0 - std::exp (-twoPi * 6000.0 / sr); // softens the top the clipping adds

                // Knob 2 is the texture, and Engine B's LFO (and DYNAMIC, set to its knob 2 target) moves it: from smooth (0) through hard
                // clipping (0.5) to wavefolding (1), where loud peaks fold back down into a gritty, broken sound.
                const double in[2] = { inL, inR };
                const double mod[2] = { modL, modR };
                double out[2];
                for (int side = 0; side < 2; ++side)
                {
                    distLowCut[side] += (in[side] - distLowCut[side]) * lowCut;
                    const auto x = (in[side] - distLowCut[side]) * drive;
                    const auto texture = juce::jlimit (0.0, 1.0, effFeedback + mod[side] * 0.25);
                    const auto smooth = fastTanh (x);
                    const auto hard = juce::jlimit (-1.0, 1.0, x);
                    const auto folded = std::sin (x);
                    const auto shaped = texture < 0.5 ? smooth + (hard - smooth) * texture * 2.0
                                                      : hard + (folded - hard) * (texture - 0.5) * 2.0;
                    distTone[side] += (shaped - distTone[side]) * tone;
                    out[side] = distTone[side] * 0.4; // clipped to full scale is far louder than what went in
                }
                wetL = out[0];
                wetR = out[1];
                break;
            }
            case duckedReverb:
            {
                // Follows the sidechain (the playing itself, or the external sidechain): quick to duck
                // (5 ms), slow to let go (300 ms), so the reverb swells back in once you stop.
                const auto level = std::abs (sidechain[i]);
                duckEnv += (level - duckEnv) * (level > duckEnv ? duckAttack : duckRelease);

                // Knob 1 sets how easily it ducks: the threshold falls from -12 to -48 dB, and 12 dB
                // above it the reverb is gone completely.
                const auto overDb = juce::Decibels::gainToDecibels (duckEnv, -100.0) - (-12.0 - p.param1 * 36.0);
                const auto duck = juce::jlimit (0.0, 1.0, overDb / 12.0);

                // Each new duck refreshes the reverb: the old tail is drained for 150 ms while it can't be
                // heard, so what blooms when you stop is only the latest phrase.
                if (duck > 0.5 && duckReleased)
                {
                    duckReleased = false;
                    drainLeft = (int) (0.15 * sr);
                }
                else if (duck < 0.1)
                {
                    duckReleased = true;
                }

                // Knob 2 sets the decay, 0.5 to 10 s, as on the Reverb.
                const auto decaySeconds = drainLeft > 0 ? 0.05 : 0.5 * std::pow (20.0, effFeedback);
                drainLeft = std::max (0, drainLeft - 1);
                double tailL = 0.0, tailR = 0.0;
                reverbTail (inL, inR, decaySeconds, modL, modR, tailL, tailR);
                wetL = tailL * (1.0 - duck);
                wetR = tailR * (1.0 - duck);
                break;
            }
            case glitch:
            {
                bufL[(size_t) writeIdx] = inL;
                bufR[(size_t) writeIdx] = inR;

                // Each slot (knob 1: 20 to 600 ms) rolls the dice. Knob 2 is the chance a slot glitches, nudged by
                // Engine B's LFO. A glitch grabs what was just played, 50 to 100% of a slot long, and plays it
                // one to three times, forwards or reversed at random, while the live sound is muted.
                const auto slot = (0.02 + p.param1 * 0.58) * sr;
                if (! glitchActive && --glitchSlotLeft <= 0)
                {
                    glitchSlotLeft = (int) slot;
                    if (random.nextDouble() < effFeedback + modL * 0.3)
                    {
                        glitchLen = std::max (2, (int) (slot * (0.5 + 0.5 * random.nextDouble())));
                        for (int k = 0; k < glitchLen; ++k)
                        {
                            const auto from = (size_t) ((writeIdx - glitchLen + 1 + k + bufSize) & mask);
                            glitchBuf[0][(size_t) k] = bufL[from];
                            glitchBuf[1][(size_t) k] = bufR[from];
                        }
                        glitchReverse = random.nextBool();
                        glitchRepeats = 1 + random.nextInt (3);
                        glitchPos = 0.0;
                        glitchActive = true;
                    }
                }

                // Mute or unmute the live sound over 3 ms rather than cutting it, which would click.
                glitchLive += ((glitchActive ? 0.0 : 1.0) - glitchLive) * glitchFade;
                wetL = inL * glitchLive;
                wetR = inR * glitchLive;

                if (glitchActive)
                {
                    // The 0.5x/2x clock switch plays the snippets an octave down or up.
                    const auto at = glitchReverse ? (double) glitchLen - 1.0 - glitchPos : glitchPos;
                    const auto i0 = (size_t) at;
                    const auto i1 = std::min (i0 + 1, (size_t) glitchLen - 1);
                    const auto frac = at - std::floor (at);
                    const auto fadeLen = 0.003 * sr; // 3 ms fades at each end of a pass, so the seams don't click
                    const auto edge = std::min ({ 1.0, glitchPos / fadeLen, ((double) glitchLen - glitchPos) / fadeLen });
                    wetL += (glitchBuf[0][i0] * (1.0 - frac) + glitchBuf[0][i1] * frac) * edge;
                    wetR += (glitchBuf[1][i0] * (1.0 - frac) + glitchBuf[1][i1] * frac) * edge;

                    glitchPos += speed;
                    if (glitchPos >= (double) glitchLen)
                    {
                        glitchPos = 0.0;
                        if (--glitchRepeats == 0)
                        {
                            glitchActive = false;
                            glitchSlotLeft = 0; // roll again straight away, so at full chance it never stops chopping
                        }
                    }
                }
                break;
            }
            case vintagePitch:
            {
                // Knob 1: -12 to +12 semitones. Past one semitone either side it snaps to whole semitones so
                // fifths and octaves land in tune; inside that it is free, for a slight detune. Engine B's LFO
                // adds up to half a semitone of wobble, and the 0.5x/2x clock switch drops or raises an octave.
                const auto knob = -12.0 + p.param1 * 24.0;
                const auto semitones = std::abs (knob) < 1.0 ? knob : std::round (knob);
                const auto ratio = std::pow (2.0, (semitones + modL * 0.5) / 12.0) * speed;

                // A 60 ms window: the splices where a head jumps back are what made the first digital pitch
                // shifters sound warbly; this keeps them.
                const auto window = 0.06 * sr;
                pitchPhase = std::fmod (pitchPhase + (1.0 - ratio) / window + 1.0, 1.0);
                const auto shiftedL = pitchShiftedRead (bufL, writeIdx, pitchPhase, window);
                const auto shiftedR = pitchShiftedRead (bufR, writeIdx, pitchPhase, window);

                // Those units ran at low sample rates, so nothing much above 8 kHz came out.
                const auto tone = 1.0 - std::exp (-twoPi * 8000.0 / sr);
                pitchTone[0] += (shiftedL - pitchTone[0]) * tone;
                pitchTone[1] += (shiftedR - pitchTone[1]) * tone;
                wetL = pitchTone[0];
                wetR = pitchTone[1];

                // Knob 2 feeds the shifted sound back in, so each pass shifts again: rising or falling
                // cascades of pitches. Kept below unity so they die away.
                const auto fb = effFeedback * 0.9;
                bufL[(size_t) writeIdx] = (float) fastTanh (inL + wetL * fb);
                bufR[(size_t) writeIdx] = (float) fastTanh (inR + wetR * fb);
                break;
            }
            case pitchDelay:
            {
                // A delay with a frequency shifter in its loop. Every repeat is shifted by the same number of
                // hertz (not semitones), so the echoes spiral up or down and drift out of tune with each other.
                // The time is a dotted eighth of the tempo, capped at 2.7 s; Engine B's LFO warps it.
                const auto target = std::min (beatSeconds * 0.75 / speed, 2.7) * sr;
                delayTime += (target - delayTime) * delayGlide;
                const auto dL = std::max (1.0, delayTime + modL * 240.0 * srScale);
                const auto dR = std::max (1.0, delayTime + modR * 240.0 * srScale);

                // Knob 1: -300 to +300 Hz per repeat, zero at the centre, finer near it.
                const auto knob = p.param1 * 2.0 - 1.0;
                const auto shiftHz = knob * std::abs (knob) * 300.0;
                shiftPhase = std::fmod (shiftPhase + shiftHz / sr + 1.0, 1.0);

                const double delayed[2] = { readInterp (delayL, delayIdx, dL), readInterp (delayR, delayIdx, dR) };
                const double in[2] = { inL, inR };
                double shifted[2];
                const auto lowCut = 1.0 - std::exp (-twoPi * 40.0 / sr);
                const auto tone = 1.0 - std::exp (-twoPi * 7000.0 / sr);
                for (int side = 0; side < 2; ++side)
                {
                    const auto x = frequencyShift (side, delayed[side], shiftPhase);
                    // Shifting down pushes lows towards 0 Hz, where they turn to rumble; cut below 40 Hz.
                    // Shifting up pushes highs into fizz; soften above 7 kHz.
                    shiftLowCut[side] += (x - shiftLowCut[side]) * lowCut;
                    shiftTone[side] += ((x - shiftLowCut[side]) - shiftTone[side]) * tone;
                    shifted[side] = shiftTone[side];
                }
                wetL = shifted[0];
                wetR = shifted[1];

                // Knob 2 is the feedback. Above about 91% the repeats run away; the tanh holds them.
                const auto fb = effFeedback * 1.1;
                delayL[(size_t) delayIdx] = (float) fastTanh (in[0] + shifted[0] * fb);
                delayR[(size_t) delayIdx] = (float) fastTanh (in[1] + shifted[1] * fb);
                delayIdx = (delayIdx + 1) & ((int) delayL.size() - 1);
                break;
            }
            default: // riser
            {
                // Knob 1 is the rise, and Engine B's LFO moves it (a ramp shape makes it rise by itself).
                // Glided over 20 ms so turning it doesn't zipper.
                riserPos += (p.param1 - riserPos) * riserGlide;
                const double in[2] = { inL, inR };
                const double mod[2] = { modL, modR };
                double filtered[2], rise[2];
                for (int side = 0; side < 2; ++side)
                {
                    // The sweep: the first half closes a low-pass from 20 kHz down to 150 Hz at the start, so it
                    // opens as the knob rises; the second half raises a high-pass from 20 Hz to 4 kHz, thinning
                    // it out. The resonance grows towards the top.
                    rise[side] = juce::jlimit (0.0, 1.0, riserPos + mod[side] * 0.5);
                    const auto lowHalf = rise[side] < 0.5;
                    const auto cutoff = lowHalf ? 150.0 * std::pow (20000.0 / 150.0, rise[side] * 2.0)
                                                : 20.0 * std::pow (4000.0 / 20.0, rise[side] * 2.0 - 1.0);
                    const auto g = std::tan (pi * std::min (cutoff, sr * 0.45) / sr);
                    const auto k = 1.0 / (0.8 + rise[side] * 1.6); // 1 / Q, Q from 0.8 to 2.4
                    // A state-variable filter (Simper's form), stable however fast the cutoff moves.
                    const auto a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                    const auto v3 = in[side] - riserIc2[side];
                    const auto v1 = a1 * riserIc1[side] + a2 * v3;
                    const auto v2 = riserIc2[side] + a2 * riserIc1[side] + a3 * v3;
                    riserIc1[side] = 2.0 * v1 - riserIc1[side];
                    riserIc2[side] = 2.0 * v2 - riserIc2[side];
                    filtered[side] = lowHalf ? v2 : in[side] - k * v1 - v2;
                }
                bufL[(size_t) writeIdx] = (float) filtered[0];
                bufR[(size_t) writeIdx] = (float) filtered[1];

                // Detune and reverb build with the rise, up to the amount knob 2 sets: two voices up to
                // 30 cents either side, and a 3 s reverb tail.
                const auto build = (rise[0] + rise[1]) * 0.5 * effFeedback;
                const auto cents = build * 30.0;
                const auto window = 0.04 * sr;
                riserPhaseUp = std::fmod (riserPhaseUp + (1.0 - std::pow (2.0, cents / 1200.0)) / window + 1.0, 1.0);
                riserPhaseDown = std::fmod (riserPhaseDown + (1.0 - std::pow (2.0, -cents / 1200.0)) / window + 1.0, 1.0);
                const auto detunedL = (pitchShiftedRead (bufL, writeIdx, riserPhaseUp, window) + pitchShiftedRead (bufL, writeIdx, riserPhaseDown, window)) * 0.5;
                const auto detunedR = (pitchShiftedRead (bufR, writeIdx, riserPhaseUp, window) + pitchShiftedRead (bufR, writeIdx, riserPhaseDown, window)) * 0.5;
                const auto voicesL = filtered[0] * (1.0 - build * 0.5) + detunedL * build;
                const auto voicesR = filtered[1] * (1.0 - build * 0.5) + detunedR * build;

                double tailL = 0.0, tailR = 0.0;
                reverbTail (voicesL, voicesR, 3.0, modL, modR, tailL, tailR);
                wetL = voicesL + tailL * build * 1.5;
                wetR = voicesR + tailR * build * 1.5;
                break;
            }
        }

        writeIdx = (writeIdx + 1) & mask;

        l[i] = (float) (inL * (1.0 - effMix * 0.6) + wetL * effMix);
        r[i] = (float) (inR * (1.0 - effMix * 0.6) + wetR * effMix);
    }
}

//==============================================================================
// 4. DYNAMICS (stereo compressor / expander with sidechain)
//==============================================================================
void ObsolescenceDynamics::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    envDb = -60.0;
    makeupLin.reset (sampleRate, smoothingSeconds);
}

void ObsolescenceDynamics::process (float* l, float* r, const float* scL, const float* scR, int numSamples, const Params& p)
{
    const auto sr = (double) sampleRate;
    const auto attCoeff = std::exp (-1.0 / (std::max (p.attack, 0.001) * sr));
    const auto relCoeff = std::exp (-1.0 / (std::max (p.release, 0.01) * sr));
    const auto scGain = 0.5 + p.sidechainSens * 1.5;
    makeupLin.setTargetValue (dbToLin (p.makeup));
    grDb = 0.0;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto scDb = linToDb (std::max (std::abs (scL[i]), std::abs (scR[i])) * scGain);
        const auto coeff = scDb > envDb ? attCoeff : relCoeff;
        envDb = coeff * envDb + (1.0 - coeff) * scDb;

        const auto makeup = makeupLin.getNextValue();

        double gr = 0.0;
        if (! p.bypassed)
        {
            if (! p.expander)
            {
                const auto over = envDb - p.threshold;
                if (over > 0.0)
                    gr = -over * (1.0 - 1.0 / std::max (p.ratio, 1.0));
            }
            else
            {
                const auto under = p.threshold - envDb;
                if (under > 0.0)
                    gr = -juce::jlimit (0.0, 36.0, under * (1.0 - 1.0 / std::max (p.ratio, 1.2)) * 1.4);
            }
        }

        grDb = std::min (grDb, gr);
        // Bypass skips the gain change but still runs the output saturator.
        const auto gain = p.bypassed ? 1.0 : dbToLin (gr) * makeup;
        l[i] = (float) (fastTanh (l[i] * gain));
        r[i] = (float) (fastTanh (r[i] * gain));
    }
}
