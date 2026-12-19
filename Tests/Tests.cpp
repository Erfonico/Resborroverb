#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "../Source/Dsp/ReverbEngine.h"
#include "../Source/Update/UpdateLogic.h"
#include <cmath>

using namespace resb;

namespace
{
    constexpr double sr = 48000.0;

    double rmsDb (const std::vector<float>& v, int from, int to)
    {
        double s = 0;
        for (int i = from; i < to; ++i)
            s += (double) v[(size_t) i] * v[(size_t) i];
        return 10.0 * std::log10 (s / juce::jmax (1, to - from) + 1.0e-20);
    }

    struct Run { std::vector<float> l, r; };

    Run render (const Params& p, const std::vector<float>& in, int blockSize = 256)
    {
        ReverbEngine e;
        e.setParams (p);
        e.prepare (sr);
        Run out { in, in };
        for (int pos = 0; pos < (int) in.size(); pos += blockSize)
        {
            const int n = juce::jmin (blockSize, (int) in.size() - pos);
            e.setParams (p);
            e.process (out.l.data() + pos, out.r.data() + pos, n);
        }
        return out;
    }

    std::vector<float> noise (int n, float amp, juce::uint32 seed = 1)
    {
        juce::Random rnd ((juce::int64) seed);
        std::vector<float> v ((size_t) n);
        for (auto& x : v) x = (rnd.nextFloat() * 2.0f - 1.0f) * amp;
        return v;
    }

    bool allFinite (const Run& r, float limit)
    {
        for (size_t i = 0; i < r.l.size(); ++i)
            if (! std::isfinite (r.l[i]) || ! std::isfinite (r.r[i]) || std::abs (r.l[i]) > limit || std::abs (r.r[i]) > limit)
                return false;
        return true;
    }
}

struct VersionTests : public juce::UnitTest
{
    VersionTests() : juce::UnitTest ("Update logic", "resb") {}

    void runTest() override
    {
        beginTest ("version comparison");
        expectEquals (update::compareVersions ("0.1.0", "0.1.0"), 0);
        expectEquals (update::compareVersions ("v0.2.0", "0.1.9"), 1);
        expectEquals (update::compareVersions ("0.9.0", "0.10.0"), -1);
        expectEquals (update::compareVersions ("1.0", "1.0.0"), 0);
        expectEquals (update::compareVersions ("1.2.3-beta", "1.2.3"), 0);

        beginTest ("release parsing");
        const juce::String json = R"({"tag_name":"v0.2.0","html_url":"https://example.test/r","assets":[
            {"name":"Resborroverb-0.2.0-macos.pkg","browser_download_url":"https://example.test/a.pkg"},
            {"name":"Resborroverb-0.2.0-windows-setup.exe","browser_download_url":"https://example.test/b.exe"},
            {"name":"SHA256SUMS.txt","browser_download_url":"https://example.test/sums"}]})";
        auto mac = update::parseRelease (json, ".pkg");
        expect (mac.valid);
        expectEquals (mac.version, juce::String ("0.2.0"));
        expectEquals (mac.installerUrl, juce::String ("https://example.test/a.pkg"));
        expectEquals (mac.sumsUrl, juce::String ("https://example.test/sums"));
        auto win = update::parseRelease (json, "-windows-setup.exe");
        expectEquals (win.installerName, juce::String ("Resborroverb-0.2.0-windows-setup.exe"));
        expect (update::parseRelease (json, "").installerUrl.isEmpty());
        expect (! update::parseRelease ("not json", ".pkg").valid);

        beginTest ("checksum lookup");
        const juce::String sums = "AABB  Resborroverb-0.2.0-macos.pkg\nccdd *Resborroverb-0.2.0-windows-setup.exe\n";
        expectEquals (update::findChecksum (sums, "Resborroverb-0.2.0-macos.pkg"), juce::String ("aabb"));
        expectEquals (update::findChecksum (sums, "Resborroverb-0.2.0-windows-setup.exe"), juce::String ("ccdd"));
        expect (update::findChecksum (sums, "missing.pkg").isEmpty());
    }
};

struct EngineTests : public juce::UnitTest
{
    EngineTests() : juce::UnitTest ("Reverb engine", "resb") {}

    void runTest() override
    {
        const int n = (int) (6.0 * sr);

        beginTest ("silence in gives silence out");
        {
            auto out = render (Params {}, std::vector<float> ((size_t) n, 0.0f));
            expect (rmsDb (out.l, 0, n) < -120.0);
        }

        beginTest ("impulse tail is finite and decays");
        {
            Params p; p.mix = 1.0f; p.decaySec = 1.0f; p.mood = Dream;
            std::vector<float> in ((size_t) n, 0.0f);
            in[0] = 1.0f;
            auto out = render (p, in);
            expect (allFinite (out, 4.0f));
            const double early = rmsDb (out.l, (int) (0.1 * sr), (int) (0.25 * sr));
            const double late  = rmsDb (out.l, (int) (3.0 * sr), (int) (3.15 * sr));
            logMessage ("early " + juce::String (early, 1) + " dB, late " + juce::String (late, 1) + " dB");
            double peak = 0;
            for (int i = (int) (0.1 * sr); i < (int) (0.25 * sr); ++i) peak = juce::jmax (peak, (double) std::abs (out.l[(size_t) i]));
            logMessage ("peak of early tail " + juce::String (peak, 4));
            expect (peak > 0.002, "reverb must produce a tail");
            expect (early - late > 40.0, "tail must decay by more than 40 dB");
        }

        beginTest ("all moods stay bounded at extreme settings");
        for (int mood = 0; mood < NumMoods; ++mood)
        {
            Params p;
            p.mood = mood; p.size = 1.0f; p.decaySec = 15.0f; p.damping = 0.0f; p.mod = 1.0f; p.tone = 6.0f;
            p.width = 2.0f; p.mix = 1.0f; p.duck = 1.0f; p.lowCutHz = 20.0f; p.highCutHz = 20000.0f; p.outputDb = 0.0f;
            auto out = render (p, noise ((int) (4 * sr), 0.5f, 7 + (juce::uint32) mood));
            expect (allFinite (out, 8.0f), "mood " + juce::String (mood) + " must stay finite and bounded");
        }

        beginTest ("parameter jumps do not blow up");
        {
            ReverbEngine e;
            Params p; e.setParams (p); e.prepare (sr);
            auto in = noise ((int) (3 * sr), 0.3f);
            juce::Random rnd (42);
            bool ok = true;
            for (int pos = 0; pos + 128 <= (int) in.size(); pos += 128)
            {
                p.size = rnd.nextFloat(); p.decaySec = 0.1f + rnd.nextFloat() * 14.0f;
                p.mood = rnd.nextInt (NumMoods); p.damping = rnd.nextFloat(); p.freeze = rnd.nextInt (40) == 0;
                p.predelayMs = rnd.nextFloat() * 250.0f; p.lowCutHz = 20.0f + rnd.nextFloat() * 900.0f;
                e.setParams (p);
                std::vector<float> a (in.begin() + pos, in.begin() + pos + 128), b = a;
                e.process (a.data(), b.data(), 128);
                for (int i = 0; i < 128; ++i)
                    if (! std::isfinite (a[(size_t) i]) || std::abs (a[(size_t) i]) > 8.0f || std::abs (b[(size_t) i]) > 8.0f) ok = false;
            }
            expect (ok);
        }

        beginTest ("freeze holds the tail");
        {
            Params p; p.mix = 1.0f; p.decaySec = 1.0f;
            ReverbEngine e;
            e.setParams (p); e.prepare (sr);
            auto burst = noise ((int) (0.5 * sr), 0.5f);
            auto b2 = burst;
            e.process (burst.data(), b2.data(), (int) burst.size());
            p.freeze = true; e.setParams (p);
            std::vector<float> a ((size_t) (5 * sr), 0.0f), b = a;
            for (int pos = 0; pos < (int) a.size(); pos += 256) e.process (a.data() + pos, b.data() + pos, juce::jmin (256, (int) a.size() - pos));
            const double start = rmsDb (a, (int) (0.2 * sr), (int) (0.4 * sr));
            const double end = rmsDb (a, (int) (4.6 * sr), (int) (4.8 * sr));
            logMessage ("freeze start " + juce::String (start, 1) + " dB, end " + juce::String (end, 1) + " dB");
            expect (start > -50.0);
            expect (start - end < 3.0, "frozen tail should barely decay");
        }

        beginTest ("duck lowers the wet signal while input plays");
        {
            Params p; p.mix = 1.0f; p.duck = 0.0f;
            auto in = noise ((int) (2 * sr), 0.5f, 3);
            auto plain = render (p, in);
            p.duck = 1.0f;
            auto ducked = render (p, in);
            const double a = rmsDb (plain.l, (int) sr, (int) (2 * sr));
            const double b = rmsDb (ducked.l, (int) sr, (int) (2 * sr));
            logMessage ("plain " + juce::String (a, 1) + " dB, ducked " + juce::String (b, 1) + " dB");
            expect (a - b > 6.0, "ducking must reduce the wet level by at least 6 dB");
        }

        beginTest ("mix at zero is transparent");
        {
            Params p; p.mix = 0.0f; p.outputDb = 0.0f;
            auto in = noise (4800, 0.5f, 5);
            auto out = render (p, in);
            double err = 0;
            for (size_t i = 0; i < in.size(); ++i) err = juce::jmax (err, (double) std::abs (out.l[i] - in[i]));
            expect (err < 1.0e-4, "dry path must be untouched");
        }

        beginTest ("wet level stays close to the input across decay and size");
        for (float decay : { 0.3f, 2.4f, 10.0f })
            for (float size : { 0.2f, 0.6f, 1.0f })
            {
                Params p; p.mix = 1.0f; p.decaySec = decay; p.size = size; p.damping = 0.3f;
                auto in = noise ((int) (14 * sr), 0.25f, 11);
                auto out = render (p, in);
                const double i = rmsDb (in, (int) (11 * sr), (int) (14 * sr));
                const double o = rmsDb (out.l, (int) (11 * sr), (int) (14 * sr));
                logMessage ("decay " + juce::String (decay) + " size " + juce::String (size) + ": in " + juce::String (i, 1) + " dB, wet " + juce::String (o, 1) + " dB");
                expect (std::abs (o - i) < 10.0, "wet level should stay within 10 dB of the input");
            }
    }
};

int main()
{
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    VersionTests v;
    EngineTests e;
    runner.runTestsInCategory ("resb");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
