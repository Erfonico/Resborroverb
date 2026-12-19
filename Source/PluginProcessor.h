#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Dsp/ReverbEngine.h"
#include "Update/UpdateService.h"

namespace resb
{

namespace ids
{
    inline constexpr const char* size = "size";
    inline constexpr const char* decay = "decay";
    inline constexpr const char* predelay = "predelay";
    inline constexpr const char* damping = "damping";
    inline constexpr const char* width = "width";
    inline constexpr const char* mod = "mod";
    inline constexpr const char* tone = "tone";
    inline constexpr const char* duck = "duck";
    inline constexpr const char* sat = "sat";
    inline constexpr const char* comp = "comp";
    inline constexpr const char* lowcut = "lowcut";
    inline constexpr const char* highcut = "highcut";
    inline constexpr const char* mix = "mix";
    inline constexpr const char* output = "output";
    inline constexpr const char* mood = "mood";
    inline constexpr const char* freeze = "freeze";
}

struct FactoryPreset
{
    const char* name;
    int mood;
    float size, decay, predelay, damping, width, mod, tone, duck, sat, comp, lowcut, highcut, mix, output;
};

class ResborroverbProcessor : public juce::AudioProcessor
{
public:
    ResborroverbProcessor();
    ~ResborroverbProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Resborroverb"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // editor helpers
    juce::AudioProcessorValueTreeState& getState() { return apvts; }
    juce::UndoManager& getUndo() { return undo; }
    UpdateService& getUpdater() { return updater; }
    float getWetLevel() const { return wetLevel.load(); }
    float getGainReductionDb() const { return engine.getGainReductionDb(); }
    void toggleAB();
    int getABIndex() const { return abIndex; }
    void nextPreset (int delta);

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    Params readParams() const;

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    UpdateService updater;
    ReverbEngine engine;

    std::atomic<float>* pSize; std::atomic<float>* pDecay; std::atomic<float>* pPre; std::atomic<float>* pDamp;
    std::atomic<float>* pWidth; std::atomic<float>* pMod; std::atomic<float>* pTone; std::atomic<float>* pDuck;
    std::atomic<float>* pSat; std::atomic<float>* pComp;
    std::atomic<float>* pLow; std::atomic<float>* pHigh; std::atomic<float>* pMix; std::atomic<float>* pOut;
    std::atomic<float>* pMood; std::atomic<float>* pFreeze;

    std::vector<float> scratch;
    std::atomic<float> wetLevel { 0.0f };
    int currentPreset = 0;
    int abIndex = 0;
    juce::ValueTree abSlot[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResborroverbProcessor)
};

} // namespace resb
