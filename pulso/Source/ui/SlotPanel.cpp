#include "SlotPanel.h"
#include "LookAndFeel.h"

using namespace juce;

//==============================================================================
VelCurveView::VelCurveView (PulsoProcessor& p) : proc (p)
{
    startTimerHz (15);
    setTooltip ("VEL CURVE: how playing strength reaches this slot's layers. Drag to move the bend, "
                "scroll to change sharpness, double-click to reset.");
}

RangedAudioParameter* VelCurveView::param (const char* name) const
{
    return proc.apvts.getParameter (pid::slot (slot, name));
}

void VelCurveView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (8.0f, 5.0f);

    const float mid   = proc.apvts.getRawParameterValue (pid::slot (slot, "velMid"))->load();
    const float sharp = proc.apvts.getRawParameterValue (pid::slot (slot, "velSharp"))->load();

    // baseline
    g.setColour (Pal::redDim.withAlpha (0.6f));
    g.drawHorizontalLine ((int) r.getBottom(), r.getX(), r.getRight());

    Path p;
    for (int i = 0; i <= 64; ++i)
    {
        const float v = (float) i / 64.0f;
        const Point<float> pt (r.getX() + v * r.getWidth(), r.getBottom() - velocityCurve (v, mid, sharp) * r.getHeight());
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    g.setColour (Pal::red.withAlpha (0.25f));
    g.strokePath (p, PathStrokeType (5.0f));
    g.setColour (Pal::red);
    g.strokePath (p, PathStrokeType (2.0f));
}

void VelCurveView::mouseDown (const MouseEvent&)
{
    dragStartMid = proc.apvts.getRawParameterValue (pid::slot (slot, "velMid"))->load();
    if (auto* p = param ("velMid")) p->beginChangeGesture();
}

void VelCurveView::mouseDrag (const MouseEvent& e)
{
    if (auto* p = param ("velMid"))
    {
        const float delta = (float) e.getDistanceFromDragStartX() / (float) jmax (1, getWidth());
        p->setValueNotifyingHost (p->convertTo0to1 (jlimit (0.05f, 0.95f, dragStartMid + delta)));
    }
}

void VelCurveView::mouseUp (const MouseEvent&)
{
    if (auto* p = param ("velMid")) p->endChangeGesture();
}

void VelCurveView::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    if (auto* p = param ("velSharp"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (jlimit (0.0f, 1.0f, p->getValue() + w.deltaY * 0.15f));
        p->endChangeGesture();
    }
}

void VelCurveView::mouseDoubleClick (const MouseEvent&)
{
    for (auto* name : { "velMid", "velSharp" })
        if (auto* p = param (name))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
}

//==============================================================================
SlotMixer::SlotMixer (PulsoProcessor& p) : proc (p)
{
    for (auto* s : { &gain, &pan, &pitch })
        addAndMakeVisible (*s);
    gain.getProperties().set ("barColour", (int64) Pal::redFill.getARGB());
    gain.setTooltip ("Slot GAIN (after sample selection, does not change trigger sensitivity). Double-click resets.");
    gain.onValueChange = [this] { repaint(); };
    pan.setTooltip ("PAN (double-click resets)");
    pitch.setTooltip ("PITCH +/- 6 semitones (Shift-drag for fine, double-click resets)");
    for (auto* k : { &pan, &pitch })
    {
        k->getProperties().set ("valueColour", (int64) Pal::red.getARGB());
        k->getProperties().set ("ringColour", (int64) Pal::redDim.getARGB());
        k->setVelocityModeParameters (1.0, 1, 0.1, true, ModifierKeys::shiftModifier);
    }

    for (auto* b : { &mute, &solo })
    {
        addAndMakeVisible (*b);
        b->setClickingTogglesState (true);
        b->getProperties().set ("outline", (int64) Pal::red.getARGB());
        b->getProperties().set ("fillOn", (int64) Pal::redFill.getARGB());
        b->setColour (TextButton::textColourOffId, Pal::red);
        b->setColour (TextButton::textColourOnId, Colours::black);
    }
    setSlot (0);
}

void SlotMixer::setSlot (int s)
{
    slot = s;
    gainA.reset(); panA.reset(); pitchA.reset(); muteA.reset(); soloA.reset();
    using SA = AudioProcessorValueTreeState::SliderAttachment;
    using BA = AudioProcessorValueTreeState::ButtonAttachment;
    gainA  = std::make_unique<SA> (proc.apvts, pid::slot (s, "gain"), gain);
    panA   = std::make_unique<SA> (proc.apvts, pid::slot (s, "pan"), pan);
    pitchA = std::make_unique<SA> (proc.apvts, pid::slot (s, "pitch"), pitch);
    muteA  = std::make_unique<BA> (proc.apvts, pid::slot (s, "mute"), mute);
    soloA  = std::make_unique<BA> (proc.apvts, pid::slot (s, "solo"), solo);
    auto setDefault = [this, s] (Slider& sl, const char* name)
    {
        auto* prm = proc.apvts.getParameter (pid::slot (s, name));
        sl.setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
    };
    setDefault (gain, "gain");
    setDefault (pan, "pan");
    setDefault (pitch, "pitch");
    repaint();
}

void SlotMixer::resized()
{
    auto r = getLocalBounds().reduced (8, 2);
    gain.setBounds (r.removeFromTop (20).reduced (2, 0));
    r.removeFromTop (6);
    r.removeFromTop (12);                                 // PAN / PITCH labels
    const int w = r.getWidth() / 4;
    pan.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, jmin (r.getHeight(), w)));
    pitch.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, jmin (r.getHeight(), w)));
    mute.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (jmin (w - 6, 24), jmin (r.getHeight(), 24)));
    solo.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (jmin (w - 6, 24), jmin (r.getHeight(), 24)));
}

void SlotMixer::paint (Graphics& g)
{
    auto r = getLocalBounds().reduced (8, 2);
    r.removeFromTop (26);
    auto labels = r.removeFromTop (12);
    const int w = labels.getWidth() / 4;
    g.setColour (Pal::red);
    g.setFont (Pal::font (11.0f, true));
    g.drawText ("PAN", labels.removeFromLeft (w), Justification::centred);
    g.drawText ("PITCH", labels.removeFromLeft (w), Justification::centred);
}

void SlotMixer::paintOverChildren (Graphics& g)
{
    g.setColour (Colours::black);
    g.setFont (Pal::font (13.0f, true));
    g.drawText (String (gain.getValue(), 1) + " dB", gain.getBounds(), Justification::centred);
}

//==============================================================================
SlotPanel::SlotPanel (PulsoProcessor& p) : proc (p), curve (p), mixer (p)
{
    addAndMakeVisible (curve);
    addChildComponent (mixer);
    setTooltip ("Use the ^ / v arrows to switch between the slot's VEL CURVE and its mixer (gain, pan, pitch, mute, solo).");
}

Rectangle<float> SlotPanel::frame() const { return getLocalBounds().toFloat().reduced (1.0f, 9.0f); }

void SlotPanel::flip()
{
    showMixer = ! showMixer;
    curve.setVisible (! showMixer);
    mixer.setVisible (showMixer);
    repaint();
}

void SlotPanel::setSlot (int s)
{
    slot = s;
    curve.setSlot (s);
    mixer.setSlot (s);
    repaint();
}

void SlotPanel::resized()
{
    auto r = frame().toNearestInt().reduced (1);
    r.removeFromTop (18);
    curve.setBounds (r);
    mixer.setBounds (r);
}

void SlotPanel::paint (Graphics& g)
{
    g.fillAll (Colours::black);
    const auto f = frame();
    g.setColour (Pal::redDim);
    g.drawRoundedRectangle (f.reduced (0.5f), 5.0f, 1.0f);

    g.setColour (Pal::red);
    g.setFont (Pal::font (15.0f));
    g.drawText (showMixer ? "SLOT " + String (slot + 1) : String ("VEL CURVE"),
                f.withHeight (20.0f).translated (0, 2), Justification::centred);

    // chevrons
    g.setColour (Pal::dim);
    const float cx = f.getCentreX();
    Path up, down;
    up.startNewSubPath (cx - 5, 7); up.lineTo (cx, 3); up.lineTo (cx + 5, 7);
    down.startNewSubPath (cx - 5, (float) getHeight() - 7); down.lineTo (cx, (float) getHeight() - 3); down.lineTo (cx + 5, (float) getHeight() - 7);
    g.strokePath (up, PathStrokeType (1.0f));
    g.strokePath (down, PathStrokeType (1.0f));
}

void SlotPanel::mouseUp (const MouseEvent& e)
{
    if (e.position.y < 10.0f || e.position.y > (float) getHeight() - 10.0f)
        flip();
}
