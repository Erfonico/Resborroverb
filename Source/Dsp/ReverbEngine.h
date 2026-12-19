#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

namespace resb
{

enum Mood { Dream = 0, Dark, Tight, Creative, NumMoods };

/** Plain values for one block of audio. Units are listed per field. */
struct Params
{
    float size       = 0.6f;    // 0..1
    float decaySec   = 2.4f;    // RT60 in seconds
    float predelayMs = 20.0f;   // milliseconds
    float damping    = 0.45f;   // 0..1 (higher = darker tail)
    float width      = 1.0f;    // 0..2
    float mod        = 0.2f;    // 0..1
    float tone       = 0.0f;    // dB tilt, -6..+6
    float duck       = 0.0f;    // 0..1
    float sat        = 0.0f;    // 0..1 saturation of the reverb
    float comp       = 0.0f;    // 0..1 compression of the reverb
    float lowCutHz   = 80.0f;
    float highCutHz  = 9000.0f;
    float mix        = 0.28f;   // 0..1
    float outputDb   = 0.0f;
    int   mood       = Dream;
    bool  freeze     = false;
};

struct BiquadCoeffs
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static BiquadCoeffs lowPass   (double sr, double f, double q);
    static BiquadCoeffs highPass  (double sr, double f, double q);
    static BiquadCoeffs lowShelf  (double sr, double f, double gainDb);
    static BiquadCoeffs highShelf (double sr, double f, double gainDb);
};

struct BiquadState
{
    float z1 = 0, z2 = 0;

    inline float process (const BiquadCoeffs& c, float x) noexcept
    {
        const float y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void reset() noexcept { z1 = z2 = 0; }
};

/** Stereo algorithmic reverb.

    Signal flow: pre-delay -> early reflections (tapped from the pre-delay line) and
    six-stage input diffusion -> 16-line feedback delay network with a Householder matrix,
    a modulated cubic-interpolated delay, an allpass diffuser and a damping filter per
    line -> tone and cut filters -> saturation (2x oversampled) -> compressor -> width ->
    duck and gate -> mix. */
class ReverbEngine
{
public:
    static constexpr int numLines = 16;
    static constexpr int numDiffusers = 6;
    static constexpr int numTaps = 10;
    static constexpr int chunk = 32;

    ReverbEngine();

    void prepare (double sampleRate);
    void reset();
    void setParams (const Params& p) noexcept { target = p; }

    /** Processes in place. l and r must both be valid, n samples each. */
    void process (float* l, float* r, int n) noexcept;

    /** RMS of the wet signal in the last processed block. */
    float getWetRms() const noexcept { return wetRms.load(); }

    /** Largest compressor gain reduction in the last block, in dB (>= 0). */
    float getGainReductionDb() const noexcept { return grMeter.load(); }

private:
    struct DelayLine
    {
        std::vector<float> buf;
        int mask = 0, w = 0;

        void prepare (int maxSamples);
        void clear();
        inline void write (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }

        /** Linear interpolation. d must be >= 1. */
        inline float read (float d) const noexcept
        {
            const int di = (int) d;
            const float fr = d - (float) di;
            const float a = buf[(size_t) ((w - di) & mask)];
            const float b = buf[(size_t) ((w - di - 1) & mask)];
            return a + fr * (b - a);
        }

        /** 4-point Hermite interpolation. d must be >= 2. */
        inline float readCubic (float d) const noexcept
        {
            const int di = (int) d;
            const float f = d - (float) di;
            const int base = w - di;
            const float y0 = buf[(size_t) ((base + 1) & mask)];
            const float y1 = buf[(size_t) (base & mask)];
            const float y2 = buf[(size_t) ((base - 1) & mask)];
            const float y3 = buf[(size_t) ((base - 2) & mask)];
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        }
    };

    struct Allpass
    {
        std::vector<float> buf;
        int idx = 0;
        float g = 0.6f;

        void prepare (int n) { buf.assign ((size_t) juce::jmax (1, n), 0.0f); idx = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); idx = 0; }
        inline float process (float x) noexcept
        {
            const float d = buf[(size_t) idx];
            const float v = x + g * d;
            buf[(size_t) idx] = v;
            if (++idx >= (int) buf.size()) idx = 0;
            return d - g * v;
        }
    };

    using Smoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;

    void updateSubBlock (int numSamples) noexcept;
    void snapSmoothers();

    double sr = 48000.0;
    Params target;

    DelayLine preL, preR;
    std::array<Allpass, numDiffusers> diffL, diffR;
    std::array<DelayLine, numLines> lines;
    std::array<Allpass, numLines> lineAp;
    std::array<int, numLines> lineApLen {};
    std::array<float, numLines> lineLen {}, lineGain {}, lpState {}, lfoPhaseA {}, lfoPhaseB {}, lfoIncA {}, lfoIncB {};

    Smoother sScale, sDecay, sCutoff, sTone, sMod, sPre, sWidth, sDuck, sSat, sComp, sLowCut, sHighCut, sMix, sOut, sIn;

    // per-sub-block values
    float curScale = 1, curMod = 0, curPre = 1, curWidth = 1, curDuck = 0, curSat = 0, curComp = 0;
    float curDry = 1, curWet = 0, curOut = 1, curIn = 1;
    float dampA = 0, norm = 1, normHold = 0.5f, diffG = 0.6f, erGain = 0.2f;
    float satDrive = 1, satBias = 0, satComp = 1;
    float compThresh = 0, compRatio = 1, compMakeup = 0;
    bool  frozen = false, wasFrozen = false;
    std::array<float, numLines> frozenLen {};
    int   mood = 0;
    float lastLow = -1, lastHigh = -1, lastTone = 1000;

    BiquadCoeffs hpC, lpC, hsC, lsC;
    BiquadState hpL, hpR, lpL, lpR, hsL, hsR, lsL, lsR;
    float erLpL = 0, erLpR = 0, erLpA = 0.5f;

    juce::dsp::Oversampling<float> oversampler { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    float satMixAmt = 0, dcR = 0.999f, erTap = 1.0f;
    float dcXL = 0, dcYL = 0, dcXR = 0, dcYR = 0;
    std::array<float, chunk> wetBufL {}, wetBufR {};

    float compGrDb = 0, compAtk = 0.99f, compRel = 0.999f;

    float env = 0, gateGain = 1, gateAmt = 0;
    int   holdCounter = 0;
    float envAtk = 0.01f, envRel = 0.0001f, gateOpen = 0.01f, gateClose = 0.001f, gateSlew = 0.001f;

    std::atomic<float> wetRms { 0.0f };
    std::atomic<float> grMeter { 0.0f };
};

} // namespace resb
