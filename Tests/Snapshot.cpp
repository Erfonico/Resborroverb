// Renders the plugin editor to a PNG so the look can be reviewed without a DAW.
//   ResborroverbSnapshot <output.png> [mood 0-3] [scale]
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    const juce::File out = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File ("snapshot.png");
    const int mood = argc > 2 ? juce::String (argv[2]).getIntValue() : 0;
    const float scale = argc > 3 ? juce::String (argv[3]).getFloatValue() : 1.0f;

    resb::ResborroverbProcessor proc;
    proc.prepareToPlay (48000.0, 512);
    proc.setCurrentProgram (mood);

    // push some audio through so the tail meter has a live level
    juce::AudioBuffer<float> buf (2, 512);
    juce::Random rnd (1);
    for (int b = 0; b < 40; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buf.setSample (ch, i, (rnd.nextFloat() - 0.5f) * 0.3f);
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setBounds (0, 0, 1000, 560);

    // let timers and attachments settle
    for (int i = 0; i < 20; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    return 0;
}
