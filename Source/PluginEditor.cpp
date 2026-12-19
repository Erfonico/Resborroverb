#include "PluginEditor.h"
#include "Gui/ResbLookAndFeel.h"

namespace resb
{

static constexpr int designW = 1000, designH = 560;

//==============================================================================
class ResborroverbEditor::Content : public juce::Component,
                                    private juce::Timer,
                                    private juce::ChangeListener
{
public:
    explicit Content (ResborroverbProcessor& p) : proc (p), apvts (p.getState())
    {
        setLookAndFeel (&laf);
        setSize (designW, designH);

        // knobs
        struct KnobSpec { const char* id; const char* label; bool warm; };
        static const KnobSpec knobSpecs[] = {
            { ids::size, "SIZE", false }, { ids::decay, "DECAY", false }, { ids::predelay, "PRE-DELAY", false },
            { ids::damping, "DAMPING", false }, { ids::width, "WIDTH", false }, { ids::mod, "MOD", false },
            { ids::tone, "TONE", false }, { ids::duck, "DUCK", true }, { ids::sat, "SAT", true }, { ids::comp, "COMP", false }
        };
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            auto& k = knobs[i];
            k.label = knobSpecs[i].label;
            k.param = apvts.getParameter (knobSpecs[i].id);
            setupSlider (k.slider, k.param, knobSpecs[i].warm ? ResbLookAndFeel::warm : ResbLookAndFeel::accent);
            k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, knobSpecs[i].id, k.slider);
            resetDoubleClick (k);
        }

        // linear sliders
        static const KnobSpec barSpecs[] = {
            { ids::lowcut, "LOW CUT", false }, { ids::highcut, "HIGH CUT", false },
            { ids::mix, "MIX", true }, { ids::output, "OUTPUT", false }
        };
        for (size_t i = 0; i < bars.size(); ++i)
        {
            auto& k = bars[i];
            k.label = barSpecs[i].label;
            k.param = apvts.getParameter (barSpecs[i].id);
            setupSlider (k.slider, k.param, barSpecs[i].warm ? ResbLookAndFeel::warm : ResbLookAndFeel::accent);
            k.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            k.slider.setColour (juce::Slider::trackColourId, barSpecs[i].warm ? ResbLookAndFeel::warm : ResbLookAndFeel::accent);
            k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, barSpecs[i].id, k.slider);
            resetDoubleClick (k);
        }

        // moods
        static const char* moodNames[] = { "Dream", "Dark", "Tight", "Creative" };
        moodParam = apvts.getParameter (ids::mood);
        moodAtt = std::make_unique<juce::ParameterAttachment> (*moodParam, [this] (float v) { showMood ((int) std::round (v)); });
        for (int i = 0; i < 4; ++i)
        {
            auto& b = moodBtns[(size_t) i];
            b.setButtonText (moodNames[i]);
            b.getProperties().set ("style", "pill");
            b.setRadioGroupId (101);
            b.setClickingTogglesState (true);
            b.onClick = [this, i] { proc.getUndo().beginNewTransaction(); moodAtt->setValueAsCompleteGesture ((float) i); };
            addAndMakeVisible (b);
        }
        moodAtt->sendInitialUpdate();

        freezeBtn.setButtonText ("FREEZE");
        freezeBtn.getProperties().set ("style", "warm");
        freezeBtn.setClickingTogglesState (true);
        freezeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ids::freeze, freezeBtn);
        addAndMakeVisible (freezeBtn);

        // header
        auto setup = [this] (juce::TextButton& b, const juce::String& text, const char* style)
        {
            b.setButtonText (text);
            b.getProperties().set ("style", style);
            addAndMakeVisible (b);
        };
        setup (prevBtn, juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xb9")), "round");
        setup (nextBtn, juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xba")), "round");
        setup (aBtn, "A", "outline");
        setup (bBtn, "B", "outline");
        setup (undoBtn, juce::String (juce::CharPointer_UTF8 ("\xe2\x86\xb6")), "outline");
        setup (redoBtn, juce::String (juce::CharPointer_UTF8 ("\xe2\x86\xb7")), "outline");
        setup (updateBtn, "v" RESBORROVERB_VERSION, "update");

        aBtn.setClickingTogglesState (false);
        bBtn.setClickingTogglesState (false);
        prevBtn.setTooltip ("Previous preset");
        nextBtn.setTooltip ("Next preset");
        undoBtn.setTooltip ("Undo");
        redoBtn.setTooltip ("Redo");

        prevBtn.onClick = [this] { proc.nextPreset (-1); repaint(); };
        nextBtn.onClick = [this] { proc.nextPreset (1); repaint(); };
        aBtn.onClick = [this] { if (proc.getABIndex() != 0) proc.toggleAB(); refreshAB(); };
        bBtn.onClick = [this] { if (proc.getABIndex() != 1) proc.toggleAB(); refreshAB(); };
        undoBtn.onClick = [this] { proc.getUndo().undo(); };
        redoBtn.onClick = [this] { proc.getUndo().redo(); };
        updateBtn.onClick = [this] { showUpdateMenu(); };
        refreshAB();

        proc.getUpdater().addChangeListener (this);
        refreshUpdateButton();
        proc.getUpdater().checkIfDue();

        startTimerHz (30);
    }

    ~Content() override
    {
        proc.getUpdater().removeChangeListener (this);
        stopTimer();
        setLookAndFeel (nullptr);
    }

    //==========================================================================
    void resized() override
    {
        prevBtn.setBounds (324, 36, 32, 36);
        nextBtn.setBounds (554, 36, 32, 36);
        aBtn.setBounds (612, 37, 40, 34);
        bBtn.setBounds (658, 37, 40, 34);
        undoBtn.setBounds (706, 37, 34, 34);
        redoBtn.setBounds (746, 37, 34, 34);
        updateBtn.setBounds (790, 37, 170, 34);

        int x = 40;
        const int widths[] = { 100, 84, 84, 116 };
        for (int i = 0; i < 4; ++i)
        {
            moodBtns[(size_t) i].setBounds (x, 96, widths[i], 40);
            x += widths[i] + 10;
        }
        freezeBtn.setBounds (860, 96, 100, 40);

        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i].slider.setBounds (knobX ((int) i), 322, 84, 84);

        for (size_t i = 0; i < bars.size(); ++i)
            bars[i].slider.setBounds (barX ((int) i), 514, 209, 20);
    }

    void paint (juce::Graphics& g) override
    {
        using juce::Colour;
        g.fillAll (Colour (0xff18181a));
        g.setGradientFill (juce::ColourGradient (Colour (0xff2e2f33), 150.0f, -40.0f, Colour (0x002e2f33), 700.0f, 300.0f, true));
        g.fillAll();
        g.setGradientFill (juce::ColourGradient (Colour (0xff26272a), 1000.0f, 620.0f, Colour (0x0026272a), 450.0f, 300.0f, true));
        g.fillAll();

        // logo
        {
            const juce::Rectangle<float> lr (40.0f, 40.0f, 28.0f, 28.0f);
            g.setGradientFill (juce::ColourGradient (Colour (0xffd0d2da), 46.0f, 44.0f, Colour (0xff3a3b40), 66.0f, 68.0f, false));
            g.fillEllipse (lr);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawEllipse (lr.reduced (0.5f), 1.0f);
            g.setColour (juce::Colour (0xff1c1d21));
            g.fillEllipse (lr.reduced (8.0f));

            g.setColour (ResbLookAndFeel::text);
            g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold).withKerningFactor (0.2f)));
            g.drawText ("RESBORROVERB", 80, 32, 240, 44, juce::Justification::centredLeft, false);
        }

        // preset pill
        {
            const juce::Rectangle<float> pill (320.0f, 32.0f, 270.0f, 44.0f);
            g.setColour (juce::Colour (0xff101012));
            g.fillRoundedRectangle (pill, 22.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (pill.reduced (0.5f), 22.0f, 1.0f);
            g.setColour (ResbLookAndFeel::text);
            g.setFont (ResbLookAndFeel::font (14.0f, false));
            g.drawText (proc.getProgramName (proc.getCurrentProgram()), pill.reduced (36.0f, 0.0f), juce::Justification::centred, true);
        }

        paintTail (g, { 40, 156, 920, 130 });

        // knob plate
        {
            const juce::Rectangle<float> plate (40.0f, 306.0f, 920.0f, 166.0f);
            g.setGradientFill (juce::ColourGradient (Colour (0xff26272a), 0.0f, plate.getY(), Colour (0xff1b1b1e), 0.0f, plate.getBottom(), false));
            g.fillRoundedRectangle (plate, 18.0f);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawRoundedRectangle (plate.reduced (0.5f), 18.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.drawLine (plate.getX() + 18.0f, plate.getY() + 1.5f, plate.getRight() - 18.0f, plate.getY() + 1.5f);
        }

        for (size_t i = 0; i < knobs.size(); ++i)
        {
            const int x = knobX ((int) i);
            g.setColour (ResbLookAndFeel::muted);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::plain).withKerningFactor (0.12f)));
            g.drawText (knobs[i].label, x - 2, 420, 88, 16, juce::Justification::centred, false);
            g.setColour (ResbLookAndFeel::text);
            g.setFont (ResbLookAndFeel::font (14.0f, true));
            g.drawText (knobs[i].param->getCurrentValueAsText(), x - 2, 437, 88, 20, juce::Justification::centred, false);
        }

        for (size_t i = 0; i < bars.size(); ++i)
        {
            const int x = barX ((int) i);
            g.setColour (ResbLookAndFeel::muted);
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::plain).withKerningFactor (0.12f)));
            g.drawText (bars[i].label, x, 490, 120, 18, juce::Justification::centredLeft, false);
            g.setColour (ResbLookAndFeel::text);
            g.setFont (ResbLookAndFeel::font (13.0f, true));
            g.drawText (bars[i].param->getCurrentValueAsText(), x + 89, 490, 120, 18, juce::Justification::centredRight, false);
        }
    }

private:
    struct Cell
    {
        juce::Slider slider;
        juce::String label;
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    static int knobX (int i) { return 56 + i * 88; }
    static int barX (int i)  { return 40 + i * 237; }

    void setupSlider (juce::Slider& s, juce::RangedAudioParameter* prm, juce::Colour colour)
    {
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setColour (juce::Slider::rotarySliderFillColourId, colour);
        s.setPopupDisplayEnabled (false, false, nullptr);
        s.setTooltip (prm != nullptr ? prm->getName (32) + ": double-click to reset" : juce::String());
        s.onDragStart = [this] { proc.getUndo().beginNewTransaction(); };
        s.onValueChange = [this] { repaint(); };
        addAndMakeVisible (s);
    }

    void resetDoubleClick (Cell& c)
    {
        c.slider.setDoubleClickReturnValue (true, c.param->convertFrom0to1 (c.param->getDefaultValue()));
    }

    void showMood (int m)
    {
        for (int i = 0; i < 4; ++i)
            moodBtns[(size_t) i].setToggleState (i == m, juce::dontSendNotification);
        repaint();
    }

    void refreshAB()
    {
        aBtn.setToggleState (proc.getABIndex() == 0, juce::dontSendNotification);
        bBtn.setToggleState (proc.getABIndex() == 1, juce::dontSendNotification);
        repaint();
    }

    //==========================================================================
    void paintTail (juce::Graphics& g, juce::Rectangle<int> r)
    {
        const auto rf = r.toFloat();
        g.setColour (juce::Colour (0xff101012));
        g.fillRoundedRectangle (rf, 18.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (rf.reduced (0.5f), 18.0f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawLine (rf.getX() + 18.0f, rf.getY() + 1.5f, rf.getRight() - 18.0f, rf.getY() + 1.5f, 2.0f);

        g.setColour (ResbLookAndFeel::muted);
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::plain).withKerningFactor (0.18f)));
        g.drawText ("TAIL", r.getX() + 24, r.getY() + 12, 100, 18, juce::Justification::centredLeft, false);

        auto* decayParam = apvts.getParameter (ids::decay);
        g.setColour (ResbLookAndFeel::accent);
        g.setFont (ResbLookAndFeel::font (20.0f, true));
        g.drawText (decayParam->getCurrentValueAsText(), r.getRight() - 224, r.getY() + 8, 200, 26, juce::Justification::centredRight, false);

        if (apvts.getRawParameterValue (ids::comp)->load() > 0.001f)
        {
            g.setColour (ResbLookAndFeel::warm);
            g.setFont (ResbLookAndFeel::font (12.0f, true));
            g.drawText ("GR -" + juce::String (grLevel, 1) + " dB", r.getX() + 90, r.getY() + 12, 120, 18, juce::Justification::centredLeft, false);
        }

        // predicted decay shape, brightened by the live wet signal
        const float decay = apvts.getRawParameterValue (ids::decay)->load();
        const int mood = juce::jlimit (0, 3, (int) std::round (apvts.getRawParameterValue (ids::mood)->load()));
        static const float decayMul[] = { 1.0f, 1.0f, 0.5f, 1.0f };
        const float rt = juce::jmax (0.1f, decay * decayMul[mood]);
        const float span = juce::jmax (0.4f, rt * 1.2f);
        const float hold = juce::jmax (0.05f, rt * 0.3f);

        constexpr int n = 56;
        const float areaX = (float) r.getX() + 24.0f, areaW = (float) r.getWidth() - 48.0f;
        const float areaB = (float) r.getBottom() - 16.0f, areaH = (float) r.getHeight() - 52.0f;
        const float gap = 5.0f, bw = (areaW - gap * (n - 1)) / (float) n;
        const float live = 0.4f + 0.6f * level;

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) (n - 1) * span;
            float db = -60.0f * t / rt;   // level in dB, reaching -60 at RT60
            if (mood == 3 && t > hold) db = -58.0f;
            const float wob = 0.9f + 0.1f * std::abs (std::sin ((float) i * 1.7f));
            const float h = juce::jmax (4.0f, areaH * wob * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f));

            g.setColour (juce::Colour::fromHSL ((200.0f - (float) i * 0.6f) / 360.0f, 0.14f, 0.88f - (float) i * 0.0055f,
                                                (1.0f - (float) i * 0.008f) * live));
            g.fillRoundedRectangle (areaX + (float) i * (bw + gap), areaB - h, bw, h, 3.0f);
        }
    }

    void timerCallback() override
    {
        grLevel = juce::jmax (proc.getGainReductionDb(), grLevel * 0.9f);
        const float rms = proc.getWetLevel();
        const float db = juce::Decibels::gainToDecibels (rms, -90.0f);
        const float target = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 54.0f);
        level = target > level ? target : level * 0.92f;
        repaint (40, 156, 920, 130);
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshUpdateButton(); }

    //==========================================================================
    void refreshUpdateButton()
    {
        using S = UpdateService::State;
        const auto s = proc.getUpdater().getSnapshot();
        juce::String text = "v" + UpdateService::currentVersion();
        bool avail = false;
        juce::String tip = "Click for update options";

        switch (s.state)
        {
            case S::Checking:    text = "Checking..."; break;
            case S::Available:   text = "Update to v" + s.latestVersion; avail = true; break;
            case S::Downloading: text = "Downloading..."; break;
            case S::Installing:  text = "Opening installer"; break;
            case S::Failed:      text = "Update failed"; tip = s.message; break;
            case S::Idle:
            case S::UpToDate:
            default: break;
        }

        updateBtn.setButtonText (text);
        updateBtn.setTooltip (tip);
        updateBtn.getProperties().set ("avail", avail);
        updateBtn.repaint();
    }

    void showUpdateMenu()
    {
        using S = UpdateService::State;
        auto& up = proc.getUpdater();
        const auto s = up.getSnapshot();
        const bool inPlace = UpdateService::canInstallInPlace();

        juce::PopupMenu m;
        if (s.state == S::Available)
            m.addItem (1, inPlace ? "Download and install v" + s.latestVersion : "Open the v" + s.latestVersion + " release page");
        m.addItem (2, inPlace ? "Check for updates" : "Open the releases page");
        if (inPlace)
            m.addItem (3, "Check automatically", true, up.isAutoCheckEnabled());
        m.addSeparator();
        m.addItem (4, "Resborroverb v" + UpdateService::currentVersion(), false, false);

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&updateBtn),
                         [this, safe = juce::Component::SafePointer<Content> (this)] (int r)
        {
            if (safe == nullptr) return;
            auto& u = proc.getUpdater();
            if (r == 1)
            {
                if (UpdateService::canInstallInPlace()) u.downloadAndInstall();
                else juce::URL (u.getSnapshot().release.pageUrl).launchInDefaultBrowser();
            }
            else if (r == 2)
            {
                if (UpdateService::canInstallInPlace()) u.checkNow();
                else juce::URL (UpdateService::releasesPageUrl()).launchInDefaultBrowser();
            }
            else if (r == 3) u.setAutoCheckEnabled (! u.isAutoCheckEnabled());
        });
    }

    //==========================================================================
    ResborroverbProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    ResbLookAndFeel laf;

    std::array<Cell, 10> knobs;
    std::array<Cell, 4> bars;
    std::array<juce::TextButton, 4> moodBtns;
    juce::TextButton freezeBtn, prevBtn, nextBtn, aBtn, bBtn, undoBtn, redoBtn, updateBtn;

    juce::RangedAudioParameter* moodParam = nullptr;
    std::unique_ptr<juce::ParameterAttachment> moodAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAtt;
    juce::TooltipWindow tooltips { this, 600 };

    float level = 0.0f;
    float grLevel = 0.0f;
};

//==============================================================================
ResborroverbEditor::ResborroverbEditor (ResborroverbProcessor& p)
    : AudioProcessorEditor (p), content (std::make_unique<Content> (p))
{
    addAndMakeVisible (*content);
    content->setBounds (0, 0, designW, designH);

    setResizable (true, true);
    setResizeLimits (500, 280, 1800, 1008);
    getConstrainer()->setFixedAspectRatio ((double) designW / (double) designH);
    setSize (designW, designH);
}

ResborroverbEditor::~ResborroverbEditor() = default;

void ResborroverbEditor::resized()
{
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) designW));
}

} // namespace resb
