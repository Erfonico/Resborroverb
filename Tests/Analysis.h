#pragma once

// Objective measures of how smooth ("natural") a reverb tail is.
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>

namespace analysis
{

/** Normalised echo density (Abel and Huang, 2006). Returns the time in milliseconds,
    counted from the first audible sample, at which the density first reaches `threshold`.
    A smooth, natural tail gets there quickly; a sparse, metallic one is slow or never. */
inline double echoDensityTimeMs (const std::vector<float>& ir, double sr, double threshold = 0.9)
{
    const int n = (int) ir.size();
    float peak = 0;
    for (float v : ir) peak = std::max (peak, std::abs (v));

    int onset = 0;
    while (onset < n && std::abs (ir[(size_t) onset]) < peak * 1.0e-3f) ++onset;

    const int win = (int) (0.02 * sr), hop = (int) (0.002 * sr);
    std::vector<double> w ((size_t) win);
    double wsum = 0;
    for (int i = 0; i < win; ++i) { w[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i + 0.5) / win); wsum += w[(size_t) i]; }

    const double expected = std::erfc (1.0 / std::sqrt (2.0));

    for (int s = onset; s + win < n && s < onset + (int) (1.0 * sr); s += hop)
    {
        double e = 0;
        for (int i = 0; i < win; ++i) e += w[(size_t) i] * (double) ir[(size_t) (s + i)] * ir[(size_t) (s + i)];
        const double sigma = std::sqrt (e / wsum);
        if (sigma <= 0) continue;

        double frac = 0;
        for (int i = 0; i < win; ++i)
            if (std::abs ((double) ir[(size_t) (s + i)]) > sigma) frac += w[(size_t) i];

        if (frac / wsum / expected >= threshold)
            return 1000.0 * (double) (s + win / 2 - onset) / sr;
    }
    return -1.0;
}

/** Standard deviation, in dB, of the tail's magnitude spectrum around its own 1/3-octave
    average, between f0 and f1. A diffuse reverb sits near 5.6 dB (Rayleigh statistics);
    strong narrow resonances, which sound metallic, push it higher. */
inline double spectralDeviationDb (const std::vector<float>& ir, double sr, double startSec, double lenSec,
                                   double f0 = 250.0, double f1 = 8000.0)
{
    const int order = 17;
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> data ((size_t) N * 2, 0.0f);

    const int s0 = (int) (startSec * sr), len = (int) (lenSec * sr);
    for (int i = 0; i < len && s0 + i < (int) ir.size() && i < N; ++i)
        data[(size_t) i] = ir[(size_t) (s0 + i)] * (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i + 0.5) / len));

    fft.performRealOnlyForwardTransform (data.data(), true);

    const int half = N / 2;
    std::vector<double> db ((size_t) half), cum ((size_t) half + 1, 0.0);
    for (int k = 0; k < half; ++k)
    {
        const double re = data[(size_t) (2 * k)], im = data[(size_t) (2 * k + 1)];
        db[(size_t) k] = 10.0 * std::log10 (re * re + im * im + 1.0e-30);
        cum[(size_t) k + 1] = cum[(size_t) k] + db[(size_t) k];
    }

    const double binHz = sr / N;
    double sum = 0, sum2 = 0;
    int count = 0;
    for (int k = (int) (f0 / binHz); k < (int) (f1 / binHz) && k < half; ++k)
    {
        const double f = k * binHz;
        const int lo = std::max (1, (int) (f / std::pow (2.0, 1.0 / 6.0) / binHz));
        const int hi = std::min (half - 1, (int) (f * std::pow (2.0, 1.0 / 6.0) / binHz));
        const double avg = (cum[(size_t) hi + 1] - cum[(size_t) lo]) / (hi - lo + 1);
        const double d = db[(size_t) k] - avg;
        sum += d; sum2 += d * d; ++count;
    }
    const double mean = sum / count;
    return std::sqrt (sum2 / count - mean * mean);
}

}
