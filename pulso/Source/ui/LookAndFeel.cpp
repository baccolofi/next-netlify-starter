#include "LookAndFeel.h"

using namespace juce;

void Pal::fillTextured (Graphics& g, Rectangle<float> r, Colour top, Colour bottom, int seed)
{
    g.setGradientFill (ColourGradient (top, 0, r.getY(), bottom, 0, r.getBottom(), false));
    g.fillRect (r);

    // fine horizontal grain, deterministic so it doesn't shimmer on repaint
    Random rng (seed);
    for (float y = r.getY(); y < r.getBottom(); y += 1.0f)
    {
        const float a = rng.nextFloat() * 0.035f;
        g.setColour ((rng.nextBool() ? Colours::white : Colours::black).withAlpha (a));
        g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
    }
}

PulsoLook::PulsoLook()
{
    setColour (ResizableWindow::backgroundColourId, Pal::knobRow);
    setColour (PopupMenu::backgroundColourId, Colour (0xff1c1a16));
    setColour (PopupMenu::textColourId, Pal::gold);
    setColour (PopupMenu::headerTextColourId, Pal::goldDim);
    setColour (PopupMenu::highlightedBackgroundColourId, Pal::gold.withAlpha (0.18f));
    setColour (PopupMenu::highlightedTextColourId, Pal::text);
    setColour (TextEditor::backgroundColourId, Colours::black);
    setColour (TextEditor::textColourId, Pal::blueValue);
    setColour (TextEditor::outlineColourId, Pal::blueLine);
    setColour (TextEditor::focusedOutlineColourId, Pal::blueValue);
    setColour (TextEditor::highlightColourId, Pal::blueBar.withAlpha (0.5f));
    setColour (CaretComponent::caretColourId, Pal::blueValue);
    setColour (Label::textColourId, Pal::gold);
    setColour (ComboBox::backgroundColourId, Colours::black);
    setColour (ComboBox::textColourId, Pal::gold);
    setColour (ComboBox::outlineColourId, Pal::goldDim);
    setColour (ComboBox::arrowColourId, Pal::gold);
    setColour (Slider::textBoxTextColourId, Pal::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::thumbColourId, Pal::gold);
    setColour (Slider::trackColourId, Pal::khaki);
    setColour (Slider::backgroundColourId, Pal::ring);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff1c1a16));
    setColour (TooltipWindow::textColourId, Pal::gold);
    setColour (TooltipWindow::outlineColourId, Pal::goldDim);
    setColour (TextButton::buttonOnColourId, Pal::gold);
    setColour (TextButton::textColourOffId, Pal::gold);
}

void PulsoLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                  float startAngle, float endAngle, Slider& s)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float arcThick = jmax (3.0f, radius * 0.075f);
    const float r = radius - arcThick * 0.5f;

    const auto valueCol = Colour ((uint32) (int64) s.getProperties().getWithDefault ("valueColour", (int64) Pal::khaki.getARGB()));
    const auto ringCol  = Colour ((uint32) (int64) s.getProperties().getWithDefault ("ringColour", (int64) Pal::ring.getARGB()));
    const bool inactive = (bool) s.getProperties().getWithDefault ("inactive", false);

    // thin full track
    Path track;
    track.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
    g.setColour (ringCol);
    g.strokePath (track, PathStrokeType (1.2f));

    // thick value arc from the start
    const float a = startAngle + pos * (endAngle - startAngle);
    if (! inactive && pos > 0.001f)
    {
        Path value;
        value.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, a, true);
        g.setColour (valueCol);
        g.strokePath (value, PathStrokeType (arcThick, PathStrokeType::curved, PathStrokeType::butt));

        // brighter cap at the end of the arc
        Path cap;
        cap.addCentredArc (c.x, c.y, r, r, 0.0f, jmax (startAngle, a - 0.07f), a, true);
        g.setColour (valueCol.brighter (0.35f));
        g.strokePath (cap, PathStrokeType (arcThick * 1.15f, PathStrokeType::curved, PathStrokeType::butt));
    }

    // pointer: a short line floating inside the ring
    const float p0 = radius * 0.22f, p1 = radius * 0.60f;
    g.setColour (inactive ? ringCol : valueCol.brighter (0.1f));
    g.drawLine (c.x + p0 * std::sin (a), c.y - p0 * std::cos (a), c.x + p1 * std::sin (a), c.y - p1 * std::cos (a), 1.6f);
}

void PulsoLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool)
{
    // default: red-outlined black box (slot section). Callers override with properties.
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto outline = Colour ((uint32) (int64) b.getProperties().getWithDefault ("outline", (int64) Pal::redDim.getARGB()));
    const auto fill    = Colour ((uint32) (int64) b.getProperties().getWithDefault ("fillOn", (int64) Pal::redFill.getARGB()));
    const bool textOnly = (bool) b.getProperties().getWithDefault ("textOnly", false);
    if (textOnly) return;

    g.setColour (on ? fill : Colours::black);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (highlighted ? outline.brighter (0.4f) : outline);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

void PulsoLook::drawButtonText (Graphics& g, TextButton& b, bool highlighted, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const bool on = b.getToggleState();
    auto col = on ? b.findColour (TextButton::textColourOnId) : b.findColour (TextButton::textColourOffId);
    if (! b.isEnabled()) col = col.withAlpha (0.35f);
    else if (highlighted && (bool) b.getProperties().getWithDefault ("textOnly", false)) col = col.brighter (0.25f);
    g.setColour (col);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (2, 0), Justification::centred, 1);
}

void PulsoLook::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                  Slider::SliderStyle style, Slider& s)
{
    if (style != Slider::LinearBar && style != Slider::LinearBarVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
        return;
    }
    const auto fill = Colour ((uint32) (int64) s.getProperties().getWithDefault ("barColour", (int64) Pal::blueBar.getARGB()));
    auto r = Rectangle<int> (x, y, w, h).toFloat();
    g.setColour (Colours::black);
    g.fillRect (r);
    g.setColour (fill);
    g.fillRect (r.withRight (pos));
    g.setColour (fill.withAlpha (0.5f));
    g.drawRect (r, 1.0f);
}

void PulsoLook::drawBubble (Graphics& g, BubbleComponent&, const Point<float>&, const Rectangle<float>& body)
{
    g.setColour (Colour (0xff1c1a16));
    g.fillRoundedRectangle (body, 4.0f);
    g.setColour (Pal::goldDim);
    g.drawRoundedRectangle (body.reduced (0.5f), 4.0f, 1.0f);
}

void PulsoLook::drawCornerResizer (Graphics& g, int w, int h, bool over, bool)
{
    Path p;
    p.addTriangle ((float) w, 0.0f, (float) w, (float) h, 0.0f, (float) h);
    g.setColour (Pal::goldDim.withAlpha (over ? 0.55f : 0.3f));
    g.fillPath (p);
}
