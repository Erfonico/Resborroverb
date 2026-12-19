#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace resb
{

static const FactoryPreset presets[] = {
    //  name               mood        size  decay  pre  damp  width mod   tone  duck  sat   comp  low   high   mix   out
    { "Velvet Skyline",    Dream,      0.68f, 3.8f,  32, 0.50f, 1.20f, 0.25f,  1.0f, 0.00f, 0.08f, 0.10f,  90, 11000, 0.30f, 0.0f },
    { "808 Cathedral",     Dark,       0.78f, 2.9f,  18, 0.62f, 1.00f, 0.15f, -1.5f, 0.25f, 0.25f, 0.25f,  70,  6500, 0.26f, 0.0f },
    { "Vocal Glass",       Tight,      0.40f, 0.9f,  12, 0.35f, 1.10f, 0.10f,  1.5f, 0.35f, 0.10f, 0.30f, 140, 12000, 0.22f, 0.0f },
    { "Gate Rewind",       Creative,   0.55f, 1.6f,   0, 0.40f, 1.30f, 0.10f,  0.0f, 0.00f, 0.20f, 0.35f, 120, 10000, 0.35f, 0.0f },
    { "Trap Vox Plate",    Tight,      0.50f, 1.4f,  24, 0.45f, 1.00f, 0.12f,  0.5f, 0.55f, 0.15f, 0.40f, 160,  9000, 0.24f, 0.0f },
    { "Pop Air",           Dream,      0.55f, 2.2f,  28, 0.30f, 1.40f, 0.20f,  2.5f, 0.30f, 0.05f, 0.20f, 200, 14000, 0.20f, 0.0f },
    { "Boom Bap Room",     Tight,      0.62f, 1.1f,   8, 0.55f, 0.90f, 0.05f, -0.5f, 0.00f, 0.35f, 0.30f,  80,  7500, 0.28f, 0.0f },
    { "Dark Pad Bloom",    Dark,       0.90f, 7.5f,  45, 0.70f, 1.50f, 0.35f, -3.0f, 0.00f, 0.15f, 0.10f, 110,  5000, 0.38f, 0.0f },
    { "Ducked Hall",       Dream,      0.80f, 3.2f,  35, 0.42f, 1.20f, 0.22f,  0.0f, 0.70f, 0.05f, 0.20f, 130, 10000, 0.32f, 0.0f },
    { "Halo Wash",         Dream,      1.00f, 11.0f, 40, 0.38f, 1.60f, 0.40f,  1.5f, 0.20f, 0.10f, 0.00f, 150, 12000, 0.40f, -1.0f }
};
static constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

static juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

juce::AudioProcessorValueTreeState::ParameterLayout ResborroverbProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    auto add = [&l] (const char* id, const char* name, R range, float def, std::function<juce::String (float, int)> text)
    {
        l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, range, def,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction (text)));
    };

    add (ids::size,     "Size",      R (0.0f, 1.0f, 0.001f), 0.6f, percent);
    add (ids::decay,    "Decay",     R (0.1f, 15.0f, 0.01f, 0.4f), 2.4f,
         [] (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1) + " s"; });
    add (ids::predelay, "Pre-delay", R (0.0f, 250.0f, 0.1f, 0.6f), 20.0f,
         [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; });
    add (ids::damping,  "Damping",   R (0.0f, 1.0f, 0.001f), 0.45f, percent);
    add (ids::width,    "Width",     R (0.0f, 2.0f, 0.001f), 1.0f, percent);
    add (ids::mod,      "Mod",       R (0.0f, 1.0f, 0.001f), 0.2f, percent);
    add (ids::tone,     "Tone",      R (-6.0f, 6.0f, 0.01f), 0.0f,
         [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1); });
    add (ids::duck,     "Duck",      R (0.0f, 1.0f, 0.001f), 0.0f, percent);
    add (ids::sat,      "Saturation", R (0.0f, 1.0f, 0.001f), 0.0f, percent);
    add (ids::comp,     "Compressor", R (0.0f, 1.0f, 0.001f), 0.0f, percent);
    add (ids::lowcut,   "Low cut",   R (20.0f, 1000.0f, 1.0f, 0.4f), 80.0f,
         [] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; });
    add (ids::highcut,  "High cut",  R (1000.0f, 20000.0f, 1.0f, 0.4f), 9000.0f,
         [] (float v, int) { return v >= 10000.0f ? juce::String (v / 1000.0f, 0) + " kHz" : juce::String (v / 1000.0f, 1) + " kHz"; });
    add (ids::mix,      "Mix",       R (0.0f, 1.0f, 0.001f), 0.28f, percent);
    add (ids::output,   "Output",    R (-24.0f, 12.0f, 0.1f), 0.0f,
         [] (float v, int) { return juce::String (v, 1) + " dB"; });

    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mood, 1 }, "Mood",
                                                         juce::StringArray { "Dream", "Dark", "Tight", "Creative" }, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::freeze, 1 }, "Freeze", false));
    return l;
}

ResborroverbProcessor::ResborroverbProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "STATE", createLayout())
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pSize = raw (ids::size); pDecay = raw (ids::decay); pPre = raw (ids::predelay); pDamp = raw (ids::damping);
    pWidth = raw (ids::width); pMod = raw (ids::mod); pTone = raw (ids::tone); pDuck = raw (ids::duck);
    pSat = raw (ids::sat); pComp = raw (ids::comp);
    pLow = raw (ids::lowcut); pHigh = raw (ids::highcut); pMix = raw (ids::mix); pOut = raw (ids::output);
    pMood = raw (ids::mood); pFreeze = raw (ids::freeze);
}

bool ResborroverbProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    const auto in = l.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

Params ResborroverbProcessor::readParams() const
{
    Params p;
    p.size = pSize->load(); p.decaySec = pDecay->load(); p.predelayMs = pPre->load(); p.damping = pDamp->load();
    p.width = pWidth->load(); p.mod = pMod->load(); p.tone = pTone->load(); p.duck = pDuck->load();
    p.sat = pSat->load(); p.comp = pComp->load();
    p.lowCutHz = pLow->load(); p.highCutHz = pHigh->load(); p.mix = pMix->load(); p.outputDb = pOut->load();
    p.mood = juce::jlimit (0, (int) NumMoods - 1, (int) std::round (pMood->load()));
    p.freeze = pFreeze->load() > 0.5f;
    return p;
}

void ResborroverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    scratch.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    engine.setParams (readParams());
    engine.prepare (sampleRate);
}

double ResborroverbProcessor::getTailLengthSeconds() const
{
    return (double) pDecay->load() + 0.5;
}

void ResborroverbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int nIn = getTotalNumInputChannels();
    const int nOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();

    for (int ch = nIn; ch < nOut; ++ch)
        buffer.clear (ch, 0, n);

    engine.setParams (readParams());

    float* l = buffer.getWritePointer (0);

    if (nOut >= 2)
    {
        float* r = buffer.getWritePointer (1);
        if (nIn == 1)
            std::copy (l, l + n, r);

        engine.process (l, r, n);
    }
    else
    {
        // mono: run both engine channels and fold down
        int pos = 0;
        while (pos < n)
        {
            const int c = juce::jmin (n - pos, (int) scratch.size());
            std::copy (l + pos, l + pos + c, scratch.begin());
            engine.process (l + pos, scratch.data(), c);
            for (int i = 0; i < c; ++i)
                l[pos + i] = 0.5f * (l[pos + i] + scratch[(size_t) i]);
            pos += c;
        }
    }

    wetLevel.store (engine.getWetRms());
}

//==============================================================================
int ResborroverbProcessor::getNumPrograms() { return numPresets; }

const juce::String ResborroverbProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, numPresets) ? presets[i].name : juce::String();
}

void ResborroverbProcessor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, numPresets))
        return;

    currentPreset = i;
    const auto& p = presets[i];

    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };

    undo.beginNewTransaction();
    set (ids::mood, (float) p.mood);
    set (ids::size, p.size); set (ids::decay, p.decay); set (ids::predelay, p.predelay); set (ids::damping, p.damping);
    set (ids::width, p.width); set (ids::mod, p.mod); set (ids::tone, p.tone); set (ids::duck, p.duck);
    set (ids::sat, p.sat); set (ids::comp, p.comp);
    set (ids::lowcut, p.lowcut); set (ids::highcut, p.highcut); set (ids::mix, p.mix); set (ids::output, p.output);
    set (ids::freeze, 0.0f);
}

void ResborroverbProcessor::nextPreset (int delta)
{
    setCurrentProgram ((currentPreset + delta + numPresets) % numPresets);
}

void ResborroverbProcessor::toggleAB()
{
    if (! abSlot[0].isValid()) abSlot[0] = apvts.copyState();
    if (! abSlot[1].isValid()) abSlot[1] = apvts.copyState();

    abSlot[abIndex] = apvts.copyState();
    abIndex ^= 1;
    apvts.replaceState (abSlot[abIndex].createCopy());
}

//==============================================================================
void ResborroverbProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ResborroverbProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, numPresets - 1, (int) tree.getProperty ("preset", 0));
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* ResborroverbProcessor::createEditor()
{
    return new ResborroverbEditor (*this);
}

} // namespace resb

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new resb::ResborroverbProcessor();
}
