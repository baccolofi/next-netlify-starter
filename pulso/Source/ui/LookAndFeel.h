#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace Pal
{
    // warm hardware panels
    const juce::Colour header    { 0xff39352f };
    const juce::Colour header2   { 0xff2f2c27 };
    const juce::Colour knobRow   { 0xff24221c };
    const juce::Colour strip     { 0xff000000 };
    const juce::Colour gold      { 0xffd9c186 };
    const juce::Colour goldDim   { 0xff8f8260 };
    const juce::Colour khaki     { 0xff8c7d58 };   // knob value arc
    const juce::Colour ring      { 0xff4f4838 };   // knob thin track

    // red slot section
    const juce::Colour red       { 0xffdc5046 };
    const juce::Colour redDim    { 0xff7a2a24 };
    const juce::Colour redFill   { 0xffc8463f };

    // steel-blue parameter boxes
    const juce::Colour blueLabel { 0xff96afc3 };
    const juce::Colour blueValue { 0xff8cc3e1 };
    const juce::Colour blueLine  { 0xff37505f };
    const juce::Colour blueBar   { 0xff5f8799 };

    // scope
    const juce::Colour scopeTop  { 0xff0a0e15 };
    const juce::Colour scopeBot  { 0xff0e1622 };
    const juce::Colour wave      { 0xff4b4b4e };
    const juce::Colour waveEdge  { 0xffdcdcd7 };
    const juce::Colour thrLine   { 0xffc86e32 };
    const juce::Colour hit       { 0xffeb5a3c };

    // meters
    const juce::Colour ledGreen  { 0xff46c846 };
    const juce::Colour ledYellow { 0xffe6be28 };

    // generic
    const juce::Colour text      { 0xffe6e0d2 };
    const juce::Colour dim       { 0xff6e6656 };

    // FOCUS colour scale: 0 = dark/low ... 1 = bright/high
    inline juce::Colour focusColour (float c)
    {
        c = juce::jlimit (0.0f, 1.0f, c);
        return juce::Colour::fromHSV (0.66f - 0.52f * c, 0.75f, 0.95f, 1.0f);
    }

    inline juce::Font font (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    // subtle brushed texture for the warm panels
    void fillTextured (juce::Graphics&, juce::Rectangle<float>, juce::Colour top, juce::Colour bottom, int seed);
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
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return Pal::font (juce::jmin (15.0f, h * 0.62f), true); }

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override { return Pal::font (13.0f, true); }

    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;

    juce::Font getPopupMenuFont() override { return Pal::font (14.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Pal::font (12.0f, true); }
    juce::Font getLabelFont (juce::Label&) override { return Pal::font (12.0f); }
};
