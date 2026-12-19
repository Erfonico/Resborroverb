#include "ReverbEngine.h"
#include <cmath>

namespace resb
{

//==============================================================================
static BiquadCoeffs normalise (double b0, double b1, double b2, double a0, double a1, double a2)
{
    BiquadCoeffs c;
    c.b0 = (float) (b0 / a0);
    c.b1 = (float) (b1 / a0);
    c.b2 = (float) (b2 / a0);
    c.a1 = (float) (a1 / a0);
    c.a2 = (float) (a2 / a0);
    return c;
}

BiquadCoeffs BiquadCoeffs::lowPass (double sr, double f, double q)
{
    const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), al = std::sin (w) / (2 * q);
    return normalise ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + al, -2 * cw, 1 - al);
}

BiquadCoeffs BiquadCoeffs::highPass (double sr, double f, double q)
{
    const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), al = std::sin (w) / (2 * q);
    return normalise ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
}

BiquadCoeffs BiquadCoeffs::lowShelf (double sr, double f, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), sw = std::sin (w);
    const double al = sw / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * al;
    return normalise (A * ((A + 1) - (A - 1) * cw + sA),
                      2 * A * ((A - 1) - (A + 1) * cw),
                      A * ((A + 1) - (A - 1) * cw - sA),
                      (A + 1) + (A - 1) * cw + sA,
                      -2 * ((A - 1) + (A + 1) * cw),
                      (A + 1) + (A - 1) * cw - sA);
}

BiquadCoeffs BiquadCoeffs::highShelf (double sr, double f, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), sw = std::sin (w);
    const double al = sw / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * al;
    return normalise (A * ((A + 1) + (A - 1) * cw + sA),
                      -2 * A * ((A - 1) + (A + 1) * cw),
                      A * ((A + 1) + (A - 1) * cw - sA),
                      (A + 1) - (A - 1) * cw + sA,
                      2 * ((A - 1) - (A + 1) * cw),
                      (A + 1) - (A - 1) * cw - sA);
}

//==============================================================================
ReverbEngine::ReverbEngine() = default;

void ReverbEngine::DelayLine::prepare (int maxSamples)
{
    int n = 1;
    while (n < maxSamples + 8)
        n <<= 1;
    buf.assign ((size_t) n, 0.0f);
    mask = n - 1;
    w = 0;
}

void ReverbEngine::DelayLine::clear()
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    w = 0;
}

//==============================================================================
namespace
{
    // Mutually inharmonic delay lengths (ms) keep the modes of the network spread out.
    constexpr float baseMs[ReverbEngine::numLines] = { 23.7f, 27.9f, 31.3f, 35.9f, 40.1f, 44.3f, 49.1f, 53.9f,
                                                       58.7f, 64.3f, 70.1f, 76.3f, 83.1f, 90.7f, 98.3f, 107.1f };
    // Allpass diffuser inside every feedback path.
    constexpr float lineApMs[ReverbEngine::numLines] = { 7.3f, 4.3f, 11.9f, 5.9f, 14.1f, 3.7f, 9.7f, 6.7f,
                                                         12.7f, 5.1f, 8.9f, 13.3f, 4.9f, 10.3f, 8.1f, 11.1f };
    constexpr float inApMsL[ReverbEngine::numDiffusers] = { 4.1f, 6.3f, 9.7f, 13.9f, 19.7f, 27.1f };
    constexpr float inApMsR[ReverbEngine::numDiffusers] = { 4.7f, 7.1f, 10.9f, 15.3f, 21.7f, 29.9f };

    constexpr float erMsL[ReverbEngine::numTaps] = { 7.1f, 13.7f, 19.3f, 27.9f, 34.1f, 43.7f, 53.3f, 67.1f, 79.9f, 97.3f };
    constexpr float erMsR[ReverbEngine::numTaps] = { 9.3f, 11.9f, 23.1f, 31.7f, 38.9f, 47.9f, 61.3f, 73.7f, 89.3f, 103.1f };
    constexpr float erGainTap[ReverbEngine::numTaps] = { 1.0f, -0.85f, 0.75f, -0.7f, 0.6f, -0.55f, 0.45f, -0.4f, 0.35f, -0.3f };

    constexpr int popcnt (int v) { int c = 0; while (v) { c += v & 1; v >>= 1; } return c; }
    constexpr float sgn (int v) { return (popcnt (v) & 1) ? -1.0f : 1.0f; }

    struct MoodSpec { float sizeMul, diffG, modMul, dampMul, toneOffset, decayMul, erMul; };
    constexpr MoodSpec moodSpecs[NumMoods] = {
        { 1.25f, 0.72f, 1.5f, 1.1f,  1.0f, 1.0f, 0.20f },   // Dream
        { 1.10f, 0.66f, 1.0f, 0.5f, -2.5f, 1.0f, 0.28f },   // Dark
        { 0.45f, 0.50f, 0.6f, 1.0f,  0.0f, 0.5f, 0.45f },   // Tight
        { 0.90f, 0.60f, 0.8f, 1.0f,  0.0f, 1.0f, 0.30f }    // Creative (gated)
    };

    constexpr float maxScale = 0.45f * 5.0f * 1.25f;
    constexpr float outScale = 2.6f;   // wet make-up so the tail sits near the input level at equal mix
    constexpr float inScale  = 0.28f;
    constexpr float maxPreMs = 300.0f;
}

void ReverbEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    const int maxPre = (int) ((maxPreMs + 215.0) * 0.001 * sr);
    preL.prepare (maxPre);
    preR.prepare (maxPre);

    for (int i = 0; i < numDiffusers; ++i)
    {
        diffL[(size_t) i].prepare ((int) std::round (inApMsL[i] * 0.001 * sr));
        diffR[(size_t) i].prepare ((int) std::round (inApMsR[i] * 0.001 * sr));
    }

    const int maxLine = (int) (baseMs[numLines - 1] * 0.001 * sr * maxScale) + (int) (0.012 * sr) + 16;
    for (int i = 0; i < numLines; ++i)
    {
        lines[(size_t) i].prepare (maxLine);
        lineApLen[(size_t) i] = (int) std::round (lineApMs[i] * 0.001 * sr);
        lineAp[(size_t) i].prepare (lineApLen[(size_t) i]);
        lineAp[(size_t) i].g = 0.5f;

        // two slow, unrelated LFOs per line avoid any audible periodic wobble
        lfoIncA[(size_t) i] = (float) ((0.13 + 0.023 * i) / sr);
        lfoIncB[(size_t) i] = (float) ((0.31 + 0.041 * i) / sr);
        lfoPhaseA[(size_t) i] = (float) i / (float) numLines;
        lfoPhaseB[(size_t) i] = std::fmod ((float) i * 0.381966f, 1.0f);
    }

    envAtk   = 1.0f - std::exp (-1.0f / (0.003f * (float) sr));
    envRel   = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));
    gateOpen = 1.0f - std::exp (-1.0f / (0.002f * (float) sr));
    gateClose = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
    gateSlew = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));
    compAtk = 1.0f - std::exp (-1.0f / (0.006f * (float) sr));
    compRel = 1.0f - std::exp (-1.0f / (0.14f * (float) sr));
    erLpA = std::exp (-juce::MathConstants<float>::twoPi * 7500.0f / (float) sr);
    dcR = 1.0f - juce::MathConstants<float>::twoPi * 10.0f / (float) sr;

    auto init = [this] (Smoother& s, double ramp) { s.reset (sr, ramp); };
    init (sScale, 0.25); init (sDecay, 0.15); init (sCutoff, 0.05); init (sTone, 0.05); init (sMod, 0.1);
    init (sPre, 0.15); init (sWidth, 0.05); init (sDuck, 0.05); init (sLowCut, 0.05); init (sHighCut, 0.05);
    init (sMix, 0.03); init (sOut, 0.03); init (sIn, 0.02); init (sSat, 0.05); init (sComp, 0.05);

    oversampler.initProcessing ((size_t) chunk);

    reset();
    snapSmoothers();
}

void ReverbEngine::reset()
{
    preL.clear(); preR.clear();
    for (auto& a : diffL) a.clear();
    for (auto& a : diffR) a.clear();
    for (auto& l : lines) l.clear();
    for (auto& a : lineAp) a.clear();
    lpState.fill (0.0f);
    for (auto* s : { &hpL, &hpR, &lpL, &lpR, &hsL, &hsR, &lsL, &lsR })
        s->reset();
    env = 0; gateGain = 1; gateAmt = 0; holdCounter = 0;
    compGrDb = 0; erLpL = erLpR = 0;
    dcXL = dcYL = dcXR = dcYR = 0;
    oversampler.reset();
    lastLow = lastHigh = -1; lastTone = 1000;
}

static void derive (const Params& p, double sr, float& scale, float& rt60, float& cutoff, float& tone, float& mod, float& dampMood)
{
    const auto& m = moodSpecs[juce::jlimit (0, (int) NumMoods - 1, p.mood)];
    scale  = 0.45f * std::pow (5.0f, juce::jlimit (0.0f, 1.0f, p.size)) * m.sizeMul;
    rt60   = juce::jlimit (0.1f, 20.0f, p.decaySec * m.decayMul);
    cutoff = juce::jlimit (200.0f, 18000.0f, 16000.0f * std::pow (250.0f / 16000.0f, juce::jlimit (0.0f, 1.0f, p.damping)) * m.dampMul);
    cutoff = juce::jmin (cutoff, (float) (0.45 * sr));
    tone   = juce::jlimit (-12.0f, 12.0f, p.tone + m.toneOffset);
    mod    = juce::jlimit (0.0f, 1.0f, p.mod * m.modMul);
    dampMood = m.diffG;
}

void ReverbEngine::snapSmoothers()
{
    float scale, rt60, cutoff, tone, mod, dg;
    derive (target, sr, scale, rt60, cutoff, tone, mod, dg);
    sScale.setCurrentAndTargetValue (scale);
    sDecay.setCurrentAndTargetValue (rt60);
    sCutoff.setCurrentAndTargetValue (cutoff);
    sTone.setCurrentAndTargetValue (tone);
    sMod.setCurrentAndTargetValue (mod);
    sPre.setCurrentAndTargetValue (juce::jlimit (0.0f, maxPreMs, target.predelayMs));
    sWidth.setCurrentAndTargetValue (target.width);
    sDuck.setCurrentAndTargetValue (target.duck);
    sSat.setCurrentAndTargetValue (target.sat);
    sComp.setCurrentAndTargetValue (target.comp);
    sLowCut.setCurrentAndTargetValue (target.lowCutHz);
    sHighCut.setCurrentAndTargetValue (target.highCutHz);
    sMix.setCurrentAndTargetValue (target.mix);
    sOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (target.outputDb));
    sIn.setCurrentAndTargetValue (target.freeze ? 0.0f : 1.0f);
    frozen = target.freeze;
    mood = target.mood;
    diffG = dg;
    updateSubBlock (0);
}

void ReverbEngine::updateSubBlock (int n) noexcept
{
    float scale, rt60, cutoff, tone, mod, dg;
    derive (target, sr, scale, rt60, cutoff, tone, mod, dg);

    sScale.setTargetValue (scale);
    sDecay.setTargetValue (rt60);
    sCutoff.setTargetValue (cutoff);
    sTone.setTargetValue (tone);
    sMod.setTargetValue (mod);
    sPre.setTargetValue (juce::jlimit (0.0f, maxPreMs, target.predelayMs));
    sWidth.setTargetValue (juce::jlimit (0.0f, 2.0f, target.width));
    sDuck.setTargetValue (juce::jlimit (0.0f, 1.0f, target.duck));
    sSat.setTargetValue (juce::jlimit (0.0f, 1.0f, target.sat));
    sComp.setTargetValue (juce::jlimit (0.0f, 1.0f, target.comp));
    sLowCut.setTargetValue (juce::jlimit (20.0f, 2000.0f, target.lowCutHz));
    sHighCut.setTargetValue (juce::jlimit (1000.0f, (float) (0.45 * sr), target.highCutHz));
    sMix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
    sOut.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (-36.0f, 18.0f, target.outputDb)));
    sIn.setTargetValue (target.freeze ? 0.0f : 1.0f);

    frozen = target.freeze;
    mood = juce::jlimit (0, (int) NumMoods - 1, target.mood);
    diffG = dg;
    erGain = moodSpecs[mood].erMul;

    const float cScale = sScale.skip (n);
    const float cRt60 = sDecay.skip (n);
    const float cCut = sCutoff.skip (n);
    const float cTone = sTone.skip (n);
    curMod = sMod.skip (n);
    curPre = juce::jmax (1.0f, sPre.skip (n) * 0.001f * (float) sr);
    curWidth = sWidth.skip (n);
    curDuck = sDuck.skip (n);
    curSat = sSat.skip (n);
    curComp = sComp.skip (n);
    const float low = sLowCut.skip (n), high = sHighCut.skip (n);
    const float mix = sMix.skip (n);
    curOut = sOut.skip (n);
    curIn = sIn.skip (n);

    curDry = std::cos (mix * juce::MathConstants<float>::halfPi);
    curWet = std::sin (mix * juce::MathConstants<float>::halfPi);

    erTap = juce::jlimit (0.5f, 1.6f, std::sqrt (cScale));

    float gSum = 0;
    for (int i = 0; i < numLines; ++i)
    {
        const float len = juce::jmax (6.0f, baseMs[i] * 0.001f * (float) sr * cScale);
        if (frozen)
        {
            // hold whole-sample lengths so the frozen loop is lossless
            if (! wasFrozen)
                frozenLen[(size_t) i] = std::round (lineLen[(size_t) i]);
            lineLen[(size_t) i] = frozenLen[(size_t) i];
        }
        else
        {
            lineLen[(size_t) i] = len;
        }
        const float total = len + (float) lineApLen[(size_t) i];
        const float g = frozen ? 0.99999f : juce::jmax (0.2f, std::pow (10.0f, -3.0f * total / (cRt60 * (float) sr)));
        lineGain[(size_t) i] = g;
        gSum += g;
    }

    if (! frozen)
    {
        const float gAvg = juce::jmin (0.9995f, gSum / (float) numLines);
        normHold = std::sqrt (juce::jmax (0.0004f, 1.0f - gAvg * gAvg)) / std::sqrt (juce::jmax (gAvg, 0.35f));
    }
    norm = normHold;
    wasFrozen = frozen;

    dampA = frozen ? 0.0f : std::exp (-juce::MathConstants<float>::twoPi * cCut / (float) sr);

    for (auto& a : diffL) a.g = diffG;
    for (auto& a : diffR) a.g = diffG;

    // saturation: more drive, a touch of bias for even harmonics, level compensated
    satDrive = 1.0f + 9.0f * curSat;
    satBias = 0.15f * curSat;
    satComp = 1.0f / std::pow (satDrive, 0.8f);
    satMixAmt = juce::jmin (1.0f, 4.0f * curSat);

    // compressor
    compThresh = -6.0f - 30.0f * curComp;
    compRatio = 1.0f + 7.0f * curComp;
    compMakeup = 0.3f * (-compThresh) * (1.0f - 1.0f / compRatio);

    if (std::abs (low - lastLow) > 0.001f * low)   { hpC = BiquadCoeffs::highPass (sr, low, 0.707); lastLow = low; }
    if (std::abs (high - lastHigh) > 0.001f * high) { lpC = BiquadCoeffs::lowPass (sr, high, 0.707); lastHigh = high; }
    if (std::abs (cTone - lastTone) > 0.01f)
    {
        hsC = BiquadCoeffs::highShelf (sr, 3500.0, cTone);
        lsC = BiquadCoeffs::lowShelf (sr, 250.0, -cTone * 0.6);
        lastTone = cTone;
    }
}

void ReverbEngine::process (float* l, float* r, int n) noexcept
{
    double sumSq = 0.0;
    float grMax = 0.0f;
    int pos = 0;

    while (pos < n)
    {
        const int c = juce::jmin (chunk, n - pos);
        updateSubBlock (c);

        const float modDepth = frozen ? 0.0f : (0.0001f + curMod * 0.0012f) * (float) sr;

        // ---- pass 1: pre-delay, early reflections, diffusion, FDN, tone and cuts
        for (int s = 0; s < c; ++s)
        {
            const float dryL = l[pos + s], dryR = r[pos + s];
            preL.write (dryL);
            preR.write (dryR);

            float dl = preL.read (curPre) * curIn;
            float dr = preR.read (curPre) * curIn;

            // early reflections tapped from the pre-delay line
            float erL = 0.0f, erR = 0.0f;
            for (int k = 0; k < numTaps; ++k)
            {
                erL += erGainTap[k] * preL.read (curPre + erMsL[k] * 0.001f * (float) sr * erTap);
                erR += erGainTap[k] * preR.read (curPre + erMsR[k] * 0.001f * (float) sr * erTap);
            }
            erL *= 0.5f * erGain * curIn;
            erR *= 0.5f * erGain * curIn;
            erLpL = erL + erLpA * (erLpL - erL);
            erLpR = erR + erLpA * (erLpR - erR);

            for (int k = 0; k < numDiffusers; ++k)
            {
                dl = diffL[(size_t) k].process (dl);
                dr = diffR[(size_t) k].process (dr);
            }

            // feedback delay network
            float x[numLines];
            float sum = 0.0f, wl = 0.0f, wr = 0.0f;
            for (int i = 0; i < numLines; ++i)
            {
                auto& pa = lfoPhaseA[(size_t) i];
                auto& pb = lfoPhaseB[(size_t) i];
                pa += lfoIncA[(size_t) i]; if (pa >= 1.0f) pa -= 1.0f;
                pb += lfoIncB[(size_t) i]; if (pb >= 1.0f) pb -= 1.0f;
                const float lfo = 0.6f * std::sin (juce::MathConstants<float>::twoPi * pa)
                                + 0.4f * std::sin (juce::MathConstants<float>::twoPi * pb);
                const float d = juce::jmax (3.0f, lineLen[(size_t) i] + modDepth * lfo);

                float v = lines[(size_t) i].readCubic (d);
                auto& lp = lpState[(size_t) i];
                lp = v * (1.0f - dampA) + lp * dampA;
                v = lineAp[(size_t) i].process (lp * lineGain[(size_t) i]);
                x[i] = v;
                sum += v;
                wl += v * sgn (i & 3);
                wr += v * sgn (i & 5);
            }

            const float mixTerm = sum * (2.0f / (float) numLines);
            for (int i = 0; i < numLines; ++i)
            {
                const float in = ((i & 1) ? dr : dl) * sgn (i & 6) * inScale;
                lines[(size_t) i].write (x[i] - mixTerm + in);
            }

            float wetL = wl * outScale * norm + erLpL;
            float wetR = wr * outScale * norm + erLpR;

            wetL = lsL.process (lsC, hsL.process (hsC, wetL));
            wetR = lsR.process (lsC, hsR.process (hsC, wetR));
            wetL = lpL.process (lpC, hpL.process (hpC, wetL));
            wetR = lpR.process (lpC, hpR.process (hpC, wetR));

            wetBufL[(size_t) s] = wetL;
            wetBufR[(size_t) s] = wetR;
        }

        // ---- saturation of the reverb, 2x oversampled
        {
            float* chans[2] = { wetBufL.data(), wetBufR.data() };
            juce::dsp::AudioBlock<float> block (chans, 2, (size_t) c);
            auto up = oversampler.processSamplesUp (block);
            if (curSat > 0.0005f)
            {
                const float b = satBias, tb = std::tanh (b);
                for (size_t ch = 0; ch < 2; ++ch)
                {
                    float* p = up.getChannelPointer (ch);
                    for (size_t i = 0; i < up.getNumSamples(); ++i)
                    {
                        const float xin = p[i];
                        const float y = (std::tanh (satDrive * xin + b) - tb) * satComp;
                        p[i] = xin + satMixAmt * (y - xin);
                    }
                }
            }
            oversampler.processSamplesDown (block);
        }

        // ---- pass 2: DC block, compressor, width, duck, gate, mix
        const float holdSec = juce::jmax (0.05f, 0.3f * sDecay.getTargetValue());
        const float holdSamples = holdSec * (float) sr;
        const float gateCloseNow = 1.0f - std::exp (-1.0f / (juce::jlimit (0.02f, 0.25f, holdSec * 0.1f) * (float) sr));
        (void) gateClose;

        for (int s = 0; s < c; ++s)
        {
            const float dryL = l[pos + s], dryR = r[pos + s];

            const float level = juce::jmax (std::abs (dryL), std::abs (dryR));
            env += (level > env ? envAtk : envRel) * (level - env);

            float wetL = wetBufL[(size_t) s], wetR = wetBufR[(size_t) s];

            if (curSat > 0.0005f)
            {
                const float yl = wetL - dcXL + dcR * dcYL;  dcXL = wetL;  dcYL = yl;  wetL = yl;
                const float yr = wetR - dcXR + dcR * dcYR;  dcXR = wetR;  dcYR = yr;  wetR = yr;
            }

            // stereo-linked compressor with a soft knee
            if (curComp > 0.0005f)
            {
                const float lvl = juce::jmax (std::abs (wetL), std::abs (wetR));
                const float lvlDb = 20.0f * std::log10 (lvl + 1.0e-9f);
                const float over = lvlDb - compThresh;
                constexpr float knee = 8.0f;
                float grTarget = 0.0f;
                if (2.0f * over > knee)
                    grTarget = over * (1.0f - 1.0f / compRatio);
                else if (2.0f * over > -knee)
                {
                    const float t = over + 0.5f * knee;
                    grTarget = (1.0f - 1.0f / compRatio) * t * t / (2.0f * knee);
                }
                compGrDb += (grTarget > compGrDb ? compAtk : compRel) * (grTarget - compGrDb);
                const float gain = std::exp ((compMakeup - compGrDb) * 0.11512925f);
                wetL *= gain;
                wetR *= gain;
                grMax = juce::jmax (grMax, compGrDb);
            }
            else
            {
                compGrDb = 0.0f;
            }

            const float m = 0.5f * (wetL + wetR), sd = 0.5f * (wetL - wetR) * curWidth;
            wetL = m + sd;
            wetR = m - sd;

            const float duckG = 1.0f - curDuck * juce::jlimit (0.0f, 1.0f, (env - 0.03f) / 0.3f);

            // gate for the Creative mood: the hold time follows the decay setting
            if (env > 0.02f)
                holdCounter = (int) holdSamples;
            else if (holdCounter > 0)
                --holdCounter;
            const float gateTarget = holdCounter > 0 ? 1.0f : 0.0f;
            gateGain += (gateTarget > gateGain ? gateOpen : gateCloseNow) * (gateTarget - gateGain);
            gateAmt += gateSlew * ((mood == Creative ? 1.0f : 0.0f) - gateAmt);
            const float gateG = 1.0f - gateAmt * (1.0f - gateGain);

            const float g = duckG * gateG;
            wetL *= g;
            wetR *= g;

            sumSq += 0.5 * ((double) wetL * wetL + (double) wetR * wetR);

            l[pos + s] = (dryL * curDry + wetL * curWet) * curOut;
            r[pos + s] = (dryR * curDry + wetR * curWet) * curOut;
        }

        pos += c;
    }

    wetRms.store (n > 0 ? (float) std::sqrt (sumSq / n) : 0.0f);
    grMeter.store (grMax);
}

} // namespace resb
