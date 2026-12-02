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
    resetBuffer (bufL, bufSize);
    resetBuffer (bufR, bufSize);
    resetBuffer (freezeL, freezeLen);
    resetBuffer (freezeR, freezeLen);
    resetBuffer (combL, combSize);
    resetBuffer (combR, combSize);

    std::fill (std::begin (fdnIdx), std::end (fdnIdx), 0);
    std::fill (std::begin (fdnLp), std::end (fdnLp), 0.0);
    writeIdx = freezeWrite = freezeRead = combIdx = shimPhase = 0;
    tickAccum = lfoPhase = scEnv = lpStateL = lpStateR = combLpL = combLpR = 0.0;
    prevOutL = prevOutR = currOutL = currOutR = 0.0;
    shimDcInL = shimDcInR = shimDcOutL = shimDcOutR = 0.0;
    noteRatioCurrent = noteRatioTarget;
}

void ObsolescenceEngineA::stepDsp (double inL, double inR, double p1, double p2, double effClock,
                                   const Params& p, double& wetL, double& wetR)
{
    wetL = wetR = 0.0;
    const auto eff = p.effect;

    if (eff == hallReverb || eff == shimmerVerb || eff == springTank)
    {
        const auto isShimmer = eff == shimmerVerb;
        const auto isSpring = eff == springTank;
        // The top few percent of DECAY passes unity, so the tank sustains forever and blooms into
        // a drone; the tanh in the write below keeps it from growing past full level.
        const auto decayAmt = isSpring ? 0.55 + p1 * 0.47 : 0.52 + p1 * 0.50;
        const auto damp = isSpring ? 0.25 + p2 * 0.45 : 0.15 + p2 * 0.72;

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

        // Spring: metallic dispersion chirp
        double springMod = 0.0;
        if (isSpring)
        {
            lfoPhase += 0.0012;
            if (lfoPhase > 1.0) lfoPhase -= 1.0;
            springMod = std::sin (lfoPhase * twoPi) * 0.04 * p2;
        }

        for (int c = 0; c < 4; ++c)
        {
            const auto len = isSpring ? (int) ((double) fdnLen[c] * 0.42) : fdnLen[c];
            const auto inp = c % 2 == 0 ? inL + shimL : inR + shimR;
            fdnBuf[c][(size_t) fdnIdx[c]] = (float) (fastTanh (mixed[c] * decayAmt + inp * 0.48 + springMod * taps[c]));
            fdnIdx[c] = (fdnIdx[c] + 1) % len;
        }

        wetL = (taps[0] + taps[2]) * 0.55;
        wetR = (taps[1] + taps[3]) * 0.55;

        // Feed the shimmer buffer
        bufL[(size_t) writeIdx] = (float) (wetL + inL * 0.35);
        bufR[(size_t) writeIdx] = (float) (wetR + inR * 0.35);
        writeIdx = (writeIdx + 1) & (bufSize - 1);
    }
    else if (eff == bbdChorus)
    {
        lfoPhase += 0.00001 + p1 * 0.00018;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const auto lfoL = std::sin (lfoPhase * twoPi);
        const auto lfoR = std::cos (lfoPhase * twoPi);
        constexpr double baseDelay = 280.0;
        const auto modDepth = 18.0 + p2 * 220.0;

        const auto dL = baseDelay + (lfoL * 0.5 + 0.5) * modDepth;
        const auto dR = baseDelay + (lfoR * 0.5 + 0.5) * modDepth;

        const auto iL0 = (writeIdx - (int) dL + bufSize) & (bufSize - 1);
        const auto iL1 = (iL0 - 1 + bufSize) & (bufSize - 1);
        const auto fracL = dL - std::floor (dL);
        const auto iR0 = (writeIdx - (int) dR + bufSize) & (bufSize - 1);
        const auto iR1 = (iR0 - 1 + bufSize) & (bufSize - 1);
        const auto fracR = dR - std::floor (dR);

        wetL = bufL[(size_t) iL0] * (1.0 - fracL) + bufL[(size_t) iL1] * fracL;
        wetR = bufR[(size_t) iR0] * (1.0 - fracR) + bufR[(size_t) iR1] * fracR;

        bufL[(size_t) writeIdx] = (float) (fastTanh (inL + wetR * 0.22));
        bufR[(size_t) writeIdx] = (float) (fastTanh (inR + wetL * 0.22));
        writeIdx = (writeIdx + 1) & (bufSize - 1);
    }
    else if (eff == tapeDelay)
    {
        // Synced to the tempo as the Engine B Dual Delay is: TIME spans 1/4 to 1 1/2 beats. Counted in
        // 48 kHz-equivalent steps, so the MIDI note's reclocking still bends the delay with the pitch.
        const auto beatSteps = 60.0 / juce::jlimit (40.0, 220.0, p.bpm) * 48000.0;
        const auto delaySamples = juce::jlimit (1600, bufSize - 64, (int) (beatSteps * (0.25 + p1 * 1.25)));
        // Past 90% the feedback is above unity and the echoes self-oscillate, darkening through the
        // tape-head filter while the tanh in the write holds them at full level.
        const auto fb = 0.1 + p2 * 1.0;
        lfoPhase += 0.000045;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const auto wow = std::sin (lfoPhase * twoPi) * 14.0;

        const auto dL = (double) delaySamples + wow;
        const auto dR = (double) (int) ((double) delaySamples * 0.75) - wow;
        const auto rL = (writeIdx - (int) std::floor (dL) + bufSize) & (bufSize - 1);
        const auto rR = (writeIdx - (int) std::floor (dR) + bufSize) & (bufSize - 1);

        // Tape head warmth
        lpStateL += (bufL[(size_t) rL] - lpStateL) * 0.42;
        lpStateR += (bufR[(size_t) rR] - lpStateR) * 0.42;
        wetL = lpStateL;
        wetR = lpStateR;

        bufL[(size_t) writeIdx] = (float) (fastTanh (inL + wetL * fb * 0.8 + wetR * fb * 0.2));
        bufR[(size_t) writeIdx] = (float) (fastTanh (inR + wetR * fb * 0.8 + wetL * fb * 0.2));
        writeIdx = (writeIdx + 1) & (bufSize - 1);
    }
    else if (eff == lofiCrunch)
    {
        const auto levels = std::pow (2.0, 12.0 - p1 * 9.5); // 12-bit down to 2.5-bit
        const auto grit = 1.0 + p2 * 5.0;
        wetL = std::round (fastTanh (inL * grit) * levels) / levels;
        wetR = std::round (fastTanh (inR * grit) * levels) / levels;
    }
    else if (eff == combResonator)
    {
        const auto res = 0.72 + p1 * 0.27;
        const auto spread = 1.0 + p2 * 0.08;
        // ~183 samples is about C4 at 48 kHz; the note ratio retunes it.
        const auto lenL = juce::jlimit (24, 3800, (int) (183.0 / std::max (effClock, 0.25)));
        const auto lenR = juce::jlimit (24, 3800, (int) ((double) lenL * spread));

        const auto cL = combL[(size_t) ((combIdx - lenL + combSize) & (combSize - 1))];
        const auto cR = combR[(size_t) ((combIdx - lenR + combSize) & (combSize - 1))];
        combLpL += (cL - combLpL) * 0.55;
        combLpR += (cR - combLpR) * 0.55;

        combL[(size_t) combIdx] = (float) (fastTanh (inL * 0.65 + combLpL * res));
        combR[(size_t) combIdx] = (float) (fastTanh (inR * 0.65 + combLpR * res));
        combIdx = (combIdx + 1) & (combSize - 1);

        wetL = combLpL;
        wetR = combLpR;
    }
    else if (eff == spectralFreeze)
    {
        const auto frozen = p.freezeLatch || p1 > 0.55;
        const auto blur = 0.2 + p2 * 0.75;
        if (! frozen)
        {
            freezeL[(size_t) freezeWrite] = (float) (inL);
            freezeR[(size_t) freezeWrite] = (float) (inR);
            freezeWrite = (freezeWrite + 1) % freezeLen;
        }

        freezeRead = (freezeRead + 1) % freezeLen;
        const auto pA = freezeRead;
        const auto pB = (freezeRead + freezeLen / 2) % freezeLen;
        const auto wA = 0.5 - 0.5 * std::cos (twoPi * (double) pA / freezeLen);
        const auto wB = 0.5 - 0.5 * std::cos (twoPi * (double) pB / freezeLen);

        const auto rawL = freezeL[(size_t) pA] * wA + freezeL[(size_t) pB] * wB;
        const auto rawR = freezeR[(size_t) pA] * wA + freezeR[(size_t) pB] * wB;
        lpStateL += (rawL - lpStateL) * (1.0 - blur * 0.85);
        lpStateR += (rawR - lpStateR) * (1.0 - blur * 0.85);

        wetL = frozen ? lpStateL * 1.35 : inL * 0.4 + lpStateL * 0.6;
        wetR = frozen ? lpStateR * 1.35 : inR * 0.4 + lpStateR * 0.6;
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

        // The Comb Resonator takes musical pitch from its comb length, so it steps at the base clock.
        const auto stepRate = p.effect == combResonator ? juce::jlimit (0.25, 2.0, p.baseClock)
                                                        : juce::jlimit (0.125, 3.5, effClock);

        tickAccum += stepRate * stepRateScale;
        while (tickAccum >= 1.0)
        {
            tickAccum -= 1.0;
            prevOutL = currOutL;
            prevOutR = currOutR;
            stepDsp (l[i], r[i], p1, p2, effClock, p, currOutL, currOutR);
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

    // The buffer is 65536 samples at 48 kHz. Keeping that length (scaled to the
    // sample rate) matters for Reverse Echo, whose read head can wrap round the buffer.
    maxDelay = (int) (65536.0 * srScale);
    bufSize = (int) juce::nextPowerOfTwo (maxDelay);
    resetBuffer (bufL, bufSize);
    resetBuffer (bufR, bufSize);

    writeIdx = revPosL = revPosR = 0;
    phaseL = prevPhaseL = prevPhaseR = 0.0;
    phaseR = 0.5;
    shValL = shValR = scEnv = 0.0;
    chaosL = 0.2;
    chaosR = -0.3;
    holdCountL = holdCountR = holdValL = holdValR = 0.0;
    std::fill (std::begin (apL), std::end (apL), 0.0);
    std::fill (std::begin (apR), std::end (apR), 0.0);
    svfLowL = svfBandL = svfLowR = svfBandR = 0.0;
    ringPhaseL = ringPhaseR = 0.0;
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

void ObsolescenceEngineB::process (float* l, float* r, const float* sidechain, int numSamples, const Params& p)
{
    mixSmoothed.setTargetValue (p.mix);

    if (p.bypassed)
    {
        mixSmoothed.skip (numSamples);
        return;
    }

    const auto mask = bufSize - 1;
    const auto beatSamples = (int) (60.0 / juce::jlimit (40.0, 220.0, p.bpm) * (double) sampleRate);
    const auto speed = p.clockSpeed;
    const auto sr = (double) sampleRate;

    // Linear-interpolated read `delay` samples behind the write head.
    auto readInterp = [&] (const std::vector<float>& buf, double delay)
    {
        const auto i0 = (writeIdx - (int) delay + bufSize) & mask;
        const auto i1 = (i0 - 1 + bufSize) & mask;
        const auto frac = delay - std::floor (delay);
        return buf[(size_t) i0] * (1.0 - frac) + buf[(size_t) i1] * frac;
    };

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
            case dualDelay:
            {
                const auto baseDelay = juce::jlimit (120, maxDelay - 512, (int) ((double) beatSamples * (0.25 + p.param1 * 1.25) / speed));
                const auto dL = juce::jlimit (64.0, (double) (maxDelay - 64), (double) baseDelay + modL * 240.0 * srScale);
                const auto dR = juce::jlimit (64.0, (double) (maxDelay - 64), (double) (int) ((double) baseDelay * 0.75) + modR * 240.0 * srScale);
                wetL = readInterp (bufL, dL);
                wetR = readInterp (bufR, dR);

                // Above about 91% the loop gain passes unity and the repeats run away; the tanh holds them.
                const auto fb = effFeedback * 1.1;
                bufL[(size_t) writeIdx] = (float) (fastTanh (inL + wetR * fb));
                bufR[(size_t) writeIdx] = (float) (fastTanh (inR + wetL * fb));
                break;
            }
            case granularCloud:
            {
                const auto grainSize = juce::jlimit ((int) (256.0 * srScale), (int) (16384.0 * srScale),
                                                     (int) ((900.0 + p.param1 * 9000.0) * srScale / speed));
                revPosL = (revPosL + 1) % grainSize;
                revPosR = (revPosR + (speed > 1.0 ? 2 : 1)) % grainSize;

                const auto offsetL = (int) ((modL * 0.5 + 0.5) * (double) grainSize * 1.5) + revPosL;
                const auto offsetR = (int) ((modR * 0.5 + 0.5) * (double) grainSize * 1.5) + revPosR;
                const auto winL = 0.5 - 0.5 * std::cos (twoPi * (double) revPosL / (double) grainSize);
                const auto winR = 0.5 - 0.5 * std::cos (twoPi * (double) revPosR / (double) grainSize);

                wetL = bufL[(size_t) ((writeIdx - offsetL - 64 + bufSize) & mask)] * winL * 1.4;
                wetR = bufR[(size_t) ((writeIdx - offsetR - 64 + bufSize) & mask)] * winR * 1.4;

                const auto fb = effFeedback * 0.78;
                bufL[(size_t) writeIdx] = (float) (fastTanh (inL + wetR * fb));
                bufR[(size_t) writeIdx] = (float) (fastTanh (inR + wetL * fb));
                break;
            }
            case phaserMatrix:
            {
                const auto baseFreq = 180.0 + p.param1 * 1800.0 * speed;
                const auto freqL = juce::jlimit (60.0, 12000.0, baseFreq * std::pow (2.0, modL * 2.2));
                const auto freqR = juce::jlimit (60.0, 12000.0, baseFreq * std::pow (2.0, modR * 2.2));
                const auto tL = std::tan (pi * freqL / sr);
                const auto tR = std::tan (pi * freqR / sr);
                const auto kL = (1.0 - tL) / (1.0 + tL);
                const auto kR = (1.0 - tR) / (1.0 + tR);
                const auto fb = effFeedback * 0.78;

                auto xL = fastTanh (inL + apL[5] * fb);
                auto xR = fastTanh (inR + apR[5] * fb);
                for (int s = 0; s < 6; ++s)
                {
                    const auto yL = -kL * xL + apL[s];
                    apL[s] = xL + kL * yL;
                    xL = yL;

                    const auto yR = -kR * xR + apR[s];
                    apR[s] = xR + kR * yR;
                    xR = yR;
                }
                wetL = (inL + xL) * 0.7;
                wetR = (inR + xR) * 0.7;
                break;
            }
            case flangerJet:
            {
                const auto center = (35.0 + p.param1 * 180.0) * srScale / speed;
                const auto dL = juce::jlimit (4.0 * srScale, 1024.0 * srScale, center + modL * center * 0.82);
                const auto dR = juce::jlimit (4.0 * srScale, 1024.0 * srScale, center + modR * center * 0.82);
                wetL = readInterp (bufL, dL);
                wetR = readInterp (bufR, dR);

                const auto fb = (effFeedback - 0.15) * 0.92; // bipolar: below 0.15 the feedback inverts
                bufL[(size_t) writeIdx] = (float) (fastTanh (inL + wetL * fb));
                bufR[(size_t) writeIdx] = (float) (fastTanh (inR + wetR * fb));
                break;
            }
            case clockCrush:
            {
                const auto baseStep = (1.0 + p.param1 * 38.0) * srScale / speed;
                const auto stepL = juce::jlimit (1.0, 80.0 * srScale, baseStep * (1.0 + modL * 0.85));
                const auto stepR = juce::jlimit (1.0, 80.0 * srScale, baseStep * (1.0 + modR * 0.85));
                const auto drive = 1.0 + p.param2 * 4.5;

                holdCountL += 1.0;
                if (holdCountL >= stepL)
                {
                    holdCountL -= stepL;
                    holdValL = fastTanh (inL * drive);
                }
                holdCountR += 1.0;
                if (holdCountR >= stepR)
                {
                    holdCountR -= stepR;
                    holdValR = fastTanh (inR * drive);
                }
                wetL = holdValL;
                wetR = holdValR;
                break;
            }
            case freqShifter:
            {
                const auto shiftHz = (15.0 + p.param1 * 480.0) * speed;
                const auto fL = juce::jlimit (1.0, 4000.0, shiftHz * (1.0 + modL * 0.75));
                const auto fR = juce::jlimit (1.0, 4000.0, shiftHz * (1.0 + modR * 0.75));
                ringPhaseL = std::fmod (ringPhaseL + fL / sr, 1.0);
                ringPhaseR = std::fmod (ringPhaseR + fR / sr, 1.0);

                wetL = fastTanh (inL * std::sin (ringPhaseL * twoPi) * (1.0 + effFeedback));
                wetR = fastTanh (inR * std::cos (ringPhaseR * twoPi) * (1.0 + effFeedback));
                break;
            }
            case formantFilter:
            {
                // Known quirk: near the 14 kHz top this filter can go unstable at 44.1 kHz.
                const auto baseCut = 140.0 + p.param1 * p.param1 * 5200.0 * speed;
                const auto cutL = juce::jlimit (60.0, 14000.0, baseCut * std::pow (2.0, modL * 2.5));
                const auto cutR = juce::jlimit (60.0, 14000.0, baseCut * std::pow (2.0, modR * 2.5));
                const auto q = 0.7 - effFeedback * 0.62;
                const auto fL = 2.0 * std::sin (pi * cutL / sr);
                const auto fR = 2.0 * std::sin (pi * cutR / sr);

                svfLowL += fL * svfBandL;
                svfBandL += fL * (inL - svfLowL - q * svfBandL);
                svfLowR += fR * svfBandR;
                svfBandR += fR * (inR - svfLowR - q * svfBandR);

                wetL = fastTanh (svfBandL * 0.8 + svfLowL * 0.55);
                wetR = fastTanh (svfBandR * 0.8 + svfLowR * 0.55);
                break;
            }
            default: // reverseEcho
            {
                const auto winLen = juce::jlimit ((int) (1024.0 * srScale), (int) (32768.0 * srScale),
                                                  (int) ((double) beatSamples * (0.25 + p.param1 * 0.75) / speed));
                revPosL = (revPosL + 1) % winLen;
                revPosR = (revPosR + 1) % winLen;

                const auto rIdxL = (writeIdx - (winLen - revPosL) * 2 + (int) std::floor (modL * 120.0 * srScale) + bufSize) & mask;
                const auto rIdxR = (writeIdx - (winLen - revPosR) * 2 + (int) std::floor (modR * 120.0 * srScale) + bufSize) & mask;

                wetL = bufL[(size_t) rIdxL] * std::sin (pi * (double) revPosL / (double) winLen);
                wetR = bufR[(size_t) rIdxR] * std::sin (pi * (double) revPosR / (double) winLen);

                const auto fb = effFeedback * 0.75;
                bufL[(size_t) writeIdx] = (float) (fastTanh (inL + wetR * fb));
                bufR[(size_t) writeIdx] = (float) (fastTanh (inR + wetL * fb));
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
