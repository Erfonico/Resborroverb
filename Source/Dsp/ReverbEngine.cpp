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
    constexpr float baseMs[ReverbEngine::numLines] = { 31.3f, 37.7f, 43.9f, 51.1f, 59.3f, 67.7f, 77.3f, 89.9f };
    constexpr float lfoHz[ReverbEngine::numLines]  = { 0.21f, 0.27f, 0.33f, 0.41f, 0.49f, 0.57f, 0.67f, 0.79f };
    constexpr float outL[ReverbEngine::numLines]   = { 1, -1, 1, -1, 1, -1, 1, -1 };
    constexpr float outR[ReverbEngine::numLines]   = { 1, 1, -1, -1, 1, 1, -1, -1 };
    constexpr float apMsL[4] = { 5.0f, 7.0f, 10.9f, 16.4f };
    constexpr float apMsR[4] = { 5.5f, 7.7f, 11.6f, 17.3f };

    struct MoodSpec { float sizeMul, diffG, modMul, dampMul, toneOffset, decayMul; };
    constexpr MoodSpec moodSpecs[NumMoods] = {
        { 1.25f, 0.72f, 1.5f, 1.1f,  1.0f, 1.0f },   // Dream
        { 1.10f, 0.65f, 1.0f, 0.5f, -2.5f, 1.0f },   // Dark
        { 0.45f, 0.55f, 0.6f, 1.0f,  0.0f, 0.5f },   // Tight
        { 0.90f, 0.60f, 0.8f, 1.0f,  0.0f, 0.8f }    // Creative (gated)
    };

    constexpr float maxScale = 0.35f * 6.5f * 1.25f;
    constexpr float outScale = 2.5f;   // wet make-up so the tail sits near the input level at equal mix
}

void ReverbEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    const int maxPre = (int) (0.32 * sr);
    preL.prepare (maxPre);
    preR.prepare (maxPre);

    for (int i = 0; i < 4; ++i)
    {
        apL[(size_t) i].prepare ((int) std::round (apMsL[i] * 0.001 * sr));
        apR[(size_t) i].prepare ((int) std::round (apMsR[i] * 0.001 * sr));
    }

    const int maxLine = (int) (baseMs[numLines - 1] * 0.001 * sr * maxScale) + (int) (0.004 * sr) + 16;
    for (auto& l : lines)
        l.prepare (maxLine);

    for (int i = 0; i < numLines; ++i)
    {
        lfoInc[(size_t) i] = (float) (lfoHz[i] / sr);
        lfoPhase[(size_t) i] = (float) i / (float) numLines;
    }

    envAtk   = 1.0f - std::exp (-1.0f / (0.003f * (float) sr));
    envRel   = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));
    gateOpen = 1.0f - std::exp (-1.0f / (0.002f * (float) sr));
    gateClose = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
    gateSlew = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));

    auto init = [this] (Smoother& s, double ramp) { s.reset (sr, ramp); };
    init (sScale, 0.25); init (sDecay, 0.15); init (sCutoff, 0.05); init (sTone, 0.05); init (sMod, 0.1);
    init (sPre, 0.15); init (sWidth, 0.05); init (sDuck, 0.05); init (sLowCut, 0.05); init (sHighCut, 0.05);
    init (sMix, 0.03); init (sOut, 0.03); init (sIn, 0.02);

    reset();
    snapSmoothers();
}

void ReverbEngine::reset()
{
    preL.clear(); preR.clear();
    for (auto& a : apL) a.clear();
    for (auto& a : apR) a.clear();
    for (auto& l : lines) l.clear();
    lpState.fill (0.0f);
    for (auto* s : { &hpL, &hpR, &lpL, &lpR, &hsL, &hsR, &lsL, &lsR })
        s->reset();
    env = 0; gateGain = 1; gateAmt = 0; holdCounter = 0;
    lastLow = lastHigh = -1; lastTone = 1000;
}

static void derive (const Params& p, double sr, float& scale, float& rt60, float& cutoff, float& tone, float& mod, float& dampMood)
{
    const auto& m = moodSpecs[juce::jlimit (0, (int) NumMoods - 1, p.mood)];
    scale  = 0.35f * std::pow (6.5f, juce::jlimit (0.0f, 1.0f, p.size)) * m.sizeMul;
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
    sPre.setCurrentAndTargetValue (juce::jlimit (0.0f, 300.0f, target.predelayMs));
    sWidth.setCurrentAndTargetValue (target.width);
    sDuck.setCurrentAndTargetValue (target.duck);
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
    sPre.setTargetValue (juce::jlimit (0.0f, 300.0f, target.predelayMs));
    sWidth.setTargetValue (juce::jlimit (0.0f, 2.0f, target.width));
    sDuck.setTargetValue (juce::jlimit (0.0f, 1.0f, target.duck));
    sLowCut.setTargetValue (juce::jlimit (20.0f, 2000.0f, target.lowCutHz));
    sHighCut.setTargetValue (juce::jlimit (1000.0f, (float) (0.45 * sr), target.highCutHz));
    sMix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
    sOut.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (-36.0f, 18.0f, target.outputDb)));
    sIn.setTargetValue (target.freeze ? 0.0f : 1.0f);

    frozen = target.freeze;
    mood = juce::jlimit (0, (int) NumMoods - 1, target.mood);
    diffG = dg;

    const float cScale = sScale.skip (n);
    const float cRt60 = sDecay.skip (n);
    const float cCut = sCutoff.skip (n);
    const float cTone = sTone.skip (n);
    curMod = sMod.skip (n);
    curPre = juce::jmax (1.0f, sPre.skip (n) * 0.001f * (float) sr);
    curWidth = sWidth.skip (n);
    curDuck = sDuck.skip (n);
    const float low = sLowCut.skip (n), high = sHighCut.skip (n);
    const float mix = sMix.skip (n);
    curOut = sOut.skip (n);
    curIn = sIn.skip (n);

    curDry = std::cos (mix * juce::MathConstants<float>::halfPi);
    curWet = std::sin (mix * juce::MathConstants<float>::halfPi);

    float gSum = 0;
    for (int i = 0; i < numLines; ++i)
    {
        const float len = juce::jmax (4.0f, baseMs[i] * 0.001f * (float) sr * cScale);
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
        const float g = frozen ? 0.99999f : juce::jmax (0.2f, std::pow (10.0f, -3.0f * len / (cRt60 * (float) sr)));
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

    for (auto& a : apL) a.g = diffG;
    for (auto& a : apR) a.g = diffG;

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
    int pos = 0;

    while (pos < n)
    {
        const int c = juce::jmin (32, n - pos);
        updateSubBlock (c);

        const float modDepth = frozen ? 0.0f : curMod * 0.0016f * (float) sr;
        const float holdSamples = juce::jlimit (0.08f, 0.8f, sDecay.getTargetValue() * 0.35f) * (float) sr;

        for (int s = 0; s < c; ++s)
        {
            const float dryL = l[pos + s], dryR = r[pos + s];

            // input envelope for ducking and gating
            const float level = juce::jmax (std::abs (dryL), std::abs (dryR));
            env += (level > env ? envAtk : envRel) * (level - env);

            // pre-delay + diffusion
            preL.write (dryL);
            preR.write (dryR);
            float dl = preL.read (curPre) * curIn;
            float dr = preR.read (curPre) * curIn;
            for (int k = 0; k < 4; ++k)
            {
                dl = apL[(size_t) k].process (dl);
                dr = apR[(size_t) k].process (dr);
            }

            // feedback delay network
            float x[numLines];
            float sum = 0.0f, wl = 0.0f, wr = 0.0f;
            for (int i = 0; i < numLines; ++i)
            {
                auto& ph = lfoPhase[(size_t) i];
                ph += lfoInc[(size_t) i];
                if (ph >= 1.0f) ph -= 1.0f;
                const float d = juce::jmax (2.0f, lineLen[(size_t) i] + modDepth * std::sin (juce::MathConstants<float>::twoPi * ph));

                float v = lines[(size_t) i].read (d);
                auto& lp = lpState[(size_t) i];
                lp = v * (1.0f - dampA) + lp * dampA;
                v = lp * lineGain[(size_t) i];
                x[i] = v;
                sum += v;
                wl += v * outL[i];
                wr += v * outR[i];
            }

            const float mixTerm = sum * (2.0f / (float) numLines);
            for (int i = 0; i < numLines; ++i)
            {
                const float in = ((i & 1) ? dr : dl) * ((i & 2) ? -0.4f : 0.4f);
                lines[(size_t) i].write (x[i] - mixTerm + in);
            }

            float wetL = wl * outScale * norm;
            float wetR = wr * outScale * norm;

            // tone + cuts
            wetL = lsL.process (lsC, hsL.process (hsC, wetL));
            wetR = lsR.process (lsC, hsR.process (hsC, wetR));
            wetL = lpL.process (lpC, hpL.process (hpC, wetL));
            wetR = lpR.process (lpC, hpR.process (hpC, wetR));

            // width
            const float m = 0.5f * (wetL + wetR), sd = 0.5f * (wetL - wetR) * curWidth;
            wetL = m + sd;
            wetR = m - sd;

            // ducking
            const float duckG = 1.0f - curDuck * juce::jlimit (0.0f, 1.0f, (env - 0.03f) / 0.3f);

            // gate for the Creative mood
            if (env > 0.02f)
                holdCounter = (int) holdSamples;
            else if (holdCounter > 0)
                --holdCounter;
            const float gateTarget = holdCounter > 0 ? 1.0f : 0.0f;
            gateGain += (gateTarget > gateGain ? gateOpen : gateClose) * (gateTarget - gateGain);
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
}

} // namespace resb
