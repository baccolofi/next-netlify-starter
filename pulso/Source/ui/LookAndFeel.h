#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace Pal
{
    const juce::Colour bg      { 0xff0e1217 };
    const juce::Colour panel   { 0xff161b22 };
    const juce::Colour panel2  { 0xff1d242d };
    const juce::Colour line    { 0xff2b3440 };
    const juce::Colour text    { 0xffd6dfe9 };
    const juce::Colour dim     { 0xff6c7888 };
    const juce::Colour accent  { 0xff3fe0c5 };   // mint
    const juce::Colour hit     { 0xffffb84d };   // amber
    const juce::Colour reject  { 0xffff5470 };
    const juce::Colour blue    { 0xff5aa9ff };

    // FOCUS colour scale: 0 = dark/low (deep blue) ... 1 = bright/high (yellow)
    inline juce::Colour focusColour (float c)
    {
        c = juce::jlimit (0.0f, 1.0f, c);
        return juce::Colour::fromHSV (0.66f - 0.52f * c, 0.75f, 0.95f, 1.0f);
    }

    inline juce::Font font (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }
}

class PulsoLook : public juce::LookAndFeel_V4
{
public:
    PulsoLook();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return Pal::font (12.0f, true); }

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    juce::Font getPopupMenuFont() override { return Pal::font (14.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Pal::font (12.0f, true); }
    juce::Font getLabelFont (juce::Label&) override { return Pal::font (12.0f); }
};
