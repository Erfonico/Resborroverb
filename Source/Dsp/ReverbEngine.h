#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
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

/** Stereo algorithmic reverb: pre-delay, input diffusion, 8-line feedback
    delay network with a Householder matrix, damping and modulation, followed by
    tone, cut filters, width, ducking and an optional gate. */
class ReverbEngine
{
public:
    static constexpr int numLines = 8;

    void prepare (double sampleRate);
    void reset();
    void setParams (const Params& p) noexcept { target = p; }

    /** Processes in place. l and r must both be valid, n samples each. */
    void process (float* l, float* r, int n) noexcept;

    /** RMS of the wet signal in the last processed block. */
    float getWetRms() const noexcept { return wetRms.load(); }

private:
    struct DelayLine
    {
        std::vector<float> buf;
        int mask = 0, w = 0;

        void prepare (int maxSamples);
        void clear();
        inline void write (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
        inline float read (float d) const noexcept
        {
            const int di = (int) d;
            const float fr = d - (float) di;
            const float a = buf[(size_t) ((w - di) & mask)];
            const float b = buf[(size_t) ((w - di - 1) & mask)];
            return a + fr * (b - a);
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
    std::array<Allpass, 4> apL, apR;
    std::array<DelayLine, numLines> lines;
    std::array<float, numLines> lineLen {}, lineGain {}, lpState {}, lfoPhase {}, lfoInc {};

    Smoother sScale, sDecay, sCutoff, sTone, sMod, sPre, sWidth, sDuck, sLowCut, sHighCut, sMix, sOut, sIn;

    // per-sub-block values
    float curMod = 0, curPre = 1, curWidth = 1, curDuck = 0, curDry = 1, curWet = 0, curOut = 1, curIn = 1;
    float dampA = 0, norm = 1, normHold = 0.5f, diffG = 0.6f;
    bool  frozen = false, wasFrozen = false;
    std::array<float, numLines> frozenLen {};
    int   mood = 0;
    float lastLow = -1, lastHigh = -1, lastTone = 1000;

    BiquadCoeffs hpC, lpC, hsC, lsC;
    BiquadState hpL, hpR, lpL, lpR, hsL, hsR, lsL, lsR;

    float env = 0, gateGain = 1, gateAmt = 0;
    int   holdCounter = 0;
    float envAtk = 0.01f, envRel = 0.0001f, gateOpen = 0.01f, gateClose = 0.001f, gateSlew = 0.001f;

    std::atomic<float> wetRms { 0.0f };
};

} // namespace resb
