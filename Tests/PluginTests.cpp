// Headless tests of the plugin processor: state, presets, layouts, A/B.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"

using namespace resb;

namespace
{
    void fillNoise (juce::AudioBuffer<float>& b, juce::Random& rnd, float amp)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (ch, i, (rnd.nextFloat() * 2.0f - 1.0f) * amp);
    }

    bool finiteAndBounded (const juce::AudioBuffer<float>& b, float limit)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float v = b.getSample (ch, i);
                if (! std::isfinite (v) || std::abs (v) > limit)
                    return false;
            }
        return true;
    }

    float get (ResborroverbProcessor& p, const char* id) { return *p.getState().getRawParameterValue (id); }

    void set (ResborroverbProcessor& p, const char* id, float v)
    {
        auto* prm = p.getState().getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }
}

struct PluginTests : public juce::UnitTest
{
    PluginTests() : juce::UnitTest ("Plugin processor", "resb") {}

    void runTest() override
    {
        beginTest ("state round trip");
        {
            ResborroverbProcessor a;
            set (a, ids::size, 0.83f);
            set (a, ids::decay, 6.5f);
            set (a, ids::mood, 2.0f);
            set (a, ids::freeze, 1.0f);
            juce::MemoryBlock mb;
            a.getStateInformation (mb);

            ResborroverbProcessor b;
            b.setStateInformation (mb.getData(), (int) mb.getSize());
            expectWithinAbsoluteError (get (b, ids::size), 0.83f, 0.002f);
            expectWithinAbsoluteError (get (b, ids::decay), 6.5f, 0.02f);
            expectEquals ((int) get (b, ids::mood), 2);
            expect (get (b, ids::freeze) > 0.5f);

            b.setStateInformation ("garbage", 7);   // must not crash
        }

        beginTest ("every factory preset renders cleanly in both layouts");
        for (int layout = 0; layout < 2; ++layout)
        {
            ResborroverbProcessor p;
            if (layout == 1)
            {
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (juce::AudioChannelSet::mono());
                l.outputBuses.add (juce::AudioChannelSet::mono());
                expect (p.setBusesLayout (l));
            }
            p.prepareToPlay (48000.0, 512);
            juce::Random rnd (9);

            for (int i = 0; i < p.getNumPrograms(); ++i)
            {
                p.setCurrentProgram (i);
                bool ok = true;
                for (int blk = 0; blk < 200; ++blk)
                {
                    juce::AudioBuffer<float> buf (layout == 0 ? 2 : 1, 512);
                    fillNoise (buf, rnd, blk < 100 ? 0.4f : 0.0f);
                    juce::MidiBuffer midi;
                    p.processBlock (buf, midi);
                    ok = ok && finiteAndBounded (buf, 6.0f);
                }
                expect (ok, "preset " + p.getProgramName (i) + " must stay finite");
            }
        }

        beginTest ("unusual block sizes and sample rates");
        for (double sr : { 44100.0, 96000.0, 192000.0 })
            for (int bs : { 1, 7, 64, 1024, 4096 })
            {
                ResborroverbProcessor p;
                p.prepareToPlay (sr, bs);
                juce::Random rnd (3);
                bool ok = true;
                for (int blk = 0; blk < 20; ++blk)
                {
                    juce::AudioBuffer<float> buf (2, bs);
                    fillNoise (buf, rnd, 0.5f);
                    juce::MidiBuffer midi;
                    p.processBlock (buf, midi);
                    ok = ok && finiteAndBounded (buf, 6.0f);
                }
                expect (ok, "sr " + juce::String (sr) + " block " + juce::String (bs));
            }

        beginTest ("A/B switch keeps both settings");
        {
            ResborroverbProcessor p;
            set (p, ids::size, 0.2f);
            p.toggleAB();
            expectEquals (p.getABIndex(), 1);
            set (p, ids::size, 0.9f);
            p.toggleAB();
            expectWithinAbsoluteError (get (p, ids::size), 0.2f, 0.01f);
            p.toggleAB();
            expectWithinAbsoluteError (get (p, ids::size), 0.9f, 0.01f);
        }

        beginTest ("preset navigation wraps around");
        {
            ResborroverbProcessor p;
            p.setCurrentProgram (0);
            p.nextPreset (-1);
            expectEquals (p.getCurrentProgram(), p.getNumPrograms() - 1);
            p.nextPreset (1);
            expectEquals (p.getCurrentProgram(), 0);
        }

        beginTest ("tail length follows decay");
        {
            ResborroverbProcessor p;
            set (p, ids::decay, 8.0f);
            expect (p.getTailLengthSeconds() >= 8.0);
        }
    }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    PluginTests t;
    runner.runTestsInCategory ("resb");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;
    return failures == 0 ? 0 : 1;
}
