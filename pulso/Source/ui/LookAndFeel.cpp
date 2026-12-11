#include "LookAndFeel.h"

using namespace juce;

PulsoLook::PulsoLook()
{
    setColour (ResizableWindow::backgroundColourId, Pal::bg);
    setColour (PopupMenu::backgroundColourId, Pal::panel2);
    setColour (PopupMenu::textColourId, Pal::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Pal::accent.withAlpha (0.25f));
    setColour (PopupMenu::highlightedTextColourId, Pal::text);
    setColour (TextEditor::backgroundColourId, Pal::bg);
    setColour (TextEditor::textColourId, Pal::text);
    setColour (TextEditor::outlineColourId, Pal::line);
    setColour (TextEditor::focusedOutlineColourId, Pal::accent);
    setColour (TextEditor::highlightColourId, Pal::accent.withAlpha (0.3f));
    setColour (CaretComponent::caretColourId, Pal::accent);
    setColour (Label::textColourId, Pal::text);
    setColour (ComboBox::backgroundColourId, Pal::bg);
    setColour (ComboBox::textColourId, Pal::text);
    setColour (ComboBox::outlineColourId, Pal::line);
    setColour (ComboBox::arrowColourId, Pal::dim);
    setColour (ToggleButton::textColourId, Pal::text);
    setColour (ToggleButton::tickColourId, Pal::accent);
    setColour (ToggleButton::tickDisabledColourId, Pal::dim);
    setColour (Slider::textBoxTextColourId, Pal::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::thumbColourId, Pal::accent);
    setColour (Slider::trackColourId, Pal::accent);
    setColour (Slider::backgroundColourId, Pal::line);
    setColour (TooltipWindow::backgroundColourId, Pal::panel2);
    setColour (TooltipWindow::textColourId, Pal::text);
    setColour (TooltipWindow::outlineColourId, Pal::line);
}

void PulsoLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                  float startAngle, float endAngle, Slider& s)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float thick = jmax (3.0f, radius * 0.14f);
    const float arcR = radius - thick * 0.5f;
    const bool enabled = s.isEnabled() && ! (bool) s.getProperties().getWithDefault ("inactive", false);
    const auto accent = Colour ((uint32) (int64) s.getProperties().getWithDefault ("accent", (int64) Pal::accent.getARGB()));

    // body
    g.setColour (Pal::panel2);
    g.fillEllipse (Rectangle<float> (radius * 1.38f, radius * 1.38f).withCentre (centre));
    g.setColour (Pal::line);
    g.drawEllipse (Rectangle<float> (radius * 1.38f, radius * 1.38f).withCentre (centre), 1.0f);

    // track
    Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Pal::line);
    g.strokePath (track, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

    // value arc (bipolar sliders draw from the centre)
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
    const float a0 = startAngle + zeroPos * (endAngle - startAngle);
    const float a1 = startAngle + pos * (endAngle - startAngle);
    Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (a0, a1), jmax (a0, a1), true);
    g.setColour (enabled ? accent : Pal::dim.withAlpha (0.5f));
    g.strokePath (value, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

    // pointer
    const float pr = radius * 0.62f;
    const Point<float> tip (centre.x + pr * std::sin (a1), centre.y - pr * std::cos (a1));
    const Point<float> base (centre.x + pr * 0.35f * std::sin (a1), centre.y - pr * 0.35f * std::cos (a1));
    g.setColour (enabled ? Pal::text : Pal::dim);
    g.drawLine ({ base, tip }, 2.2f);
}

void PulsoLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto accent = b.findColour (TextButton::buttonOnColourId);

    g.setColour (on ? accent.withAlpha (0.18f) : Pal::bg);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? accent : (highlighted ? Pal::dim : Pal::line));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    if (down)
    {
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (r, 4.0f);
    }
}

void PulsoLook::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const bool on = b.getToggleState();
    g.setColour (! b.isEnabled() ? Pal::dim.withAlpha (0.5f)
                                 : (on ? b.findColour (TextButton::buttonOnColourId) : b.findColour (TextButton::textColourOffId)));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 1), Justification::centred, 1);
}

void PulsoLook::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                  Slider::SliderStyle style, Slider& s)
{
    if (style != Slider::LinearBar && style != Slider::LinearBarVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
        return;
    }
    auto r = Rectangle<int> (x, y, w, h).toFloat();
    g.setColour (Pal::bg);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Pal::accent.withAlpha (0.35f));
    g.fillRoundedRectangle (r.withRight (pos), 3.0f);
    g.setColour (Pal::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
}
