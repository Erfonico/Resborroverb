#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace resb
{

/** Anthracite look with brushed-metal knobs. */
class ResbLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static inline const juce::Colour accent { 0xffdce3e6 };
    static inline const juce::Colour warm   { 0xffe3a572 };
    static inline const juce::Colour muted  { 0xffa7a8ae };
    static inline const juce::Colour text   { 0xffececee };
    static inline const juce::Colour green  { 0xffa9d8b8 };

    ResbLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff222226));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a3b40));
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff222226));
        setColour (juce::TooltipWindow::textColourId, text);
    }

    static juce::Font font (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using juce::Colour;
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const auto c = b.getCentre();
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);

        auto dir = [&] (float a, float r) { return juce::Point<float> (c.x + std::sin (a) * r, c.y - std::cos (a) * r); };
        auto line = [&] (juce::Point<float> p1, juce::Point<float> p2, float t)
        {
            g.drawLine (juce::Line<float> (p1, p2), t);
        };

        // scale ticks, lit up to the value
        for (int i = 0; i <= 10; ++i)
        {
            const float f = (float) i / 10.0f;
            const float a = startAngle + f * (endAngle - startAngle);
            g.setColour (f <= pos + 0.001f ? col : Colour (0xff55565c));
            line (dir (a, R - 1.0f), dir (a, R - (i % 5 == 0 ? 9.0f : 7.0f)), i % 5 == 0 ? 2.4f : 1.8f);
        }

        // LED arc
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, R - 11.0f, R - 11.0f, 0.0f, startAngle, endAngle, true);
            g.setColour (Colour (0xff2c2d31));
            g.strokePath (arc, juce::PathStrokeType (2.0f));

            if (pos > 0.002f)
            {
                juce::Path lit;
                lit.addCentredArc (c.x, c.y, R - 11.0f, R - 11.0f, 0.0f, startAngle, angle, true);
                g.setColour (col.withAlpha (0.35f));
                g.strokePath (lit, juce::PathStrokeType (4.0f));
                g.setColour (col);
                g.strokePath (lit, juce::PathStrokeType (2.0f));
            }
        }

        // contact shadow and well
        const float rs = R * 0.66f;
        juce::Path body;
        body.addEllipse (c.x - rs, c.y - rs, rs * 2.0f, rs * 2.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.8f), 12, { 0, 6 }).drawForPath (g, body);
        g.setColour (Colour (0xff050506));
        g.fillEllipse (c.x - rs - 2.5f, c.y - rs - 2.5f, rs * 2.0f + 5.0f, rs * 2.0f + 5.0f);

        // knurled metal skirt
        juce::ColourGradient skirt (Colour (0xffb9bbc4), c.x - rs * 0.6f, c.y - rs * 0.8f,
                                    Colour (0xff222327), c.x + rs * 0.8f, c.y + rs * 0.9f, false);
        skirt.addColour (0.30, Colour (0xff7b7d86));
        skirt.addColour (0.50, Colour (0xffa9abb4));
        skirt.addColour (0.78, Colour (0xff3a3b40));
        g.setGradientFill (skirt);
        g.fillEllipse (c.x - rs, c.y - rs, rs * 2.0f, rs * 2.0f);

        g.setColour (juce::Colours::black.withAlpha (0.38f));
        for (int i = 0; i < 72; ++i)
        {
            const float a = (float) i * juce::MathConstants<float>::twoPi / 72.0f;
            line (dir (a, rs * 0.86f), dir (a, rs - 0.5f), 1.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.28f));
        g.drawEllipse (c.x - rs, c.y - rs, rs * 2.0f, rs * 2.0f, 1.0f);

        // brushed cap
        const float rc = rs * 0.68f;
        juce::ColourGradient cap (Colour (0xff80828a), c.x - rc * 0.35f, c.y - rc * 0.5f,
                                  Colour (0xff1b1c20), c.x + rc * 0.9f, c.y + rc * 1.1f, true);
        cap.addColour (0.55, Colour (0xff383940));
        g.setGradientFill (cap);
        g.fillEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f);

        g.setColour (juce::Colours::white.withAlpha (0.045f));
        for (float r = rc * 0.18f; r < rc; r += rc * 0.11f)
            g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.7f);

        g.setColour (juce::Colours::white.withAlpha (0.32f));
        juce::Path rim;
        rim.addCentredArc (c.x, c.y, rc, rc, 0.0f, -2.2f, 0.9f, true);
        g.strokePath (rim, juce::PathStrokeType (1.1f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawEllipse (c.x - rc - 0.5f, c.y - rc - 0.5f, rc * 2.0f + 1.0f, rc * 2.0f + 1.0f, 1.0f);

        // pointer inlay
        juce::Path ptr;
        ptr.startNewSubPath (dir (angle, rs * 0.30f));
        ptr.lineTo (dir (angle, rs * 0.96f));
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.strokePath (ptr, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (0.0f, 1.0f));
        g.setColour (Colour (0xfff4f4f6));
        g.strokePath (ptr, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const auto col = s.findColour (juce::Slider::trackColourId);
        const float cy = (float) y + (float) h * 0.5f;
        const juce::Rectangle<float> track ((float) x, cy - 3.0f, (float) w, 6.0f);

        g.setColour (juce::Colour (0xff0c0c0e));
        g.fillRoundedRectangle (track, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (track, 3.0f, 1.0f);

        g.setColour (col);
        g.fillRoundedRectangle (track.withRight (juce::jmax (track.getX() + 6.0f, pos)), 3.0f);

        juce::ColourGradient thumb (juce::Colour (0xffd4d6dc), pos - 3.0f, cy - 6.0f,
                                    juce::Colour (0xff6a6c74), pos + 3.0f, cy + 6.0f, false);
        g.setGradientFill (thumb);
        g.fillEllipse (pos - 6.5f, cy - 6.5f, 13.0f, 13.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (pos - 6.5f, cy - 6.5f, 13.0f, 13.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13.0f, true); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto style = b.getProperties()["style"].toString();
        const bool on = b.getToggleState();
        const bool avail = (bool) b.getProperties()["avail"];
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float rad = style == "pill" ? r.getHeight() * 0.5f : 10.0f;
        const auto line = juce::Colours::white.withAlpha (0.16f);

        juce::Colour fill = juce::Colours::transparentBlack, border = line;

        if (style == "pill")        { if (on) fill = border = accent; }
        else if (style == "outline"){ if (on) { border = accent; fill = accent.withAlpha (0.12f); } }
        else if (style == "update") { if (avail) { fill = green; border = green; } }
        else if (style == "warm")   { if (on) { border = warm; fill = warm.withAlpha (0.14f); } }
        else if (style == "round")  { border = juce::Colours::transparentBlack; }

        g.setColour (fill);
        g.fillRoundedRectangle (r, rad);
        if (over) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r, rad); }
        if (down) { g.setColour (juce::Colours::black.withAlpha (0.15f)); g.fillRoundedRectangle (r, rad); }
        g.setColour (border);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const auto style = b.getProperties()["style"].toString();
        const bool on = b.getToggleState();
        const bool avail = (bool) b.getProperties()["avail"];

        juce::Colour c = text;
        if (style == "pill")         c = on ? juce::Colour (0xff121214) : text;
        else if (style == "outline") c = on ? accent : muted;
        else if (style == "warm")    c = on ? warm : muted;
        else if (style == "update")  c = avail ? juce::Colour (0xff14261b) : muted;

        g.setColour (c);
        g.setFont (font (style == "round" ? 18.0f : 13.0f, style != "round"));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, true);
    }
};

} // namespace resb
