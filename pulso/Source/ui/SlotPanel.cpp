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
    auto r = getLocalBounds().toFloat().reduced (6.0f, 4.0f);
    g.setColour (Pal::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);

    const float mid   = proc.apvts.getRawParameterValue (pid::slot (slot, "velMid"))->load();
    const float sharp = proc.apvts.getRawParameterValue (pid::slot (slot, "velSharp"))->load();

    // layer boundaries of the playable columns
    int n = 0;
    if (auto c = proc.getSlotContent (slot))
    {
        const int lo = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeLo"))->load() - 1;
        const int hi = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeHi"))->load() - 1;
        const uint16 mask = proc.getColumnMask (slot);
        for (int col = jmin (lo, hi); col <= jmax (lo, hi); ++col)
            if (((mask >> col) & 1) && c->columnHasPlayable (col)) ++n;
    }
    g.setColour (Pal::line);
    for (int k = 1; k < n; ++k)
        g.drawHorizontalLine ((int) (r.getBottom() - r.getHeight() * (float) k / (float) n), r.getX(), r.getRight());

    Path p;
    for (int i = 0; i <= 64; ++i)
    {
        const float v = (float) i / 64.0f;
        const Point<float> pt (r.getX() + v * r.getWidth(), r.getBottom() - velocityCurve (v, mid, sharp) * r.getHeight());
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    g.setColour (Pal::accent);
    g.strokePath (p, PathStrokeType (2.0f));

    // bend handle
    const Point<float> h (r.getX() + mid * r.getWidth(), r.getBottom() - velocityCurve (mid, mid, sharp) * r.getHeight());
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (h));

    g.setColour (Pal::dim);
    g.setFont (Pal::font (10.0f));
    g.drawText (n > 0 ? String (n) + " layers" : "no layers", getLocalBounds().reduced (6, 3), Justification::bottomRight);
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
    gain.setTextValueSuffix (" dB");
    gain.setColour (Slider::textBoxTextColourId, Pal::text);
    pan.setTooltip ("PAN (double-click resets)");
    pitch.setTooltip ("PITCH +/- 6 semitones (Shift-drag for fine, double-click resets)");
    pitch.getProperties().set ("accent", (int64) Pal::hit.getARGB());
    pan.onValueChange = pitch.onValueChange = [this] { repaint(); };

    for (auto* b : { &mute, &solo })
    {
        addAndMakeVisible (*b);
        b->setClickingTogglesState (true);
    }
    mute.setColour (TextButton::buttonOnColourId, Pal::reject);
    solo.setColour (TextButton::buttonOnColourId, Pal::hit);
    mute.setColour (TextButton::textColourOffId, Pal::dim);
    solo.setColour (TextButton::textColourOffId, Pal::dim);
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
    auto r = getLocalBounds().reduced (4);
    gain.setBounds (r.removeFromTop (20));
    r.removeFromTop (4);
    auto labels = r.removeFromBottom (12);
    juce::ignoreUnused (labels);
    const int w = r.getWidth() / 4;
    pan.setBounds (r.removeFromLeft (w));
    pitch.setBounds (r.removeFromLeft (w));
    mute.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (jmin (w - 6, 26), 22));
    solo.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (jmin (w - 6, 26), 22));
}

void SlotMixer::paint (Graphics& g)
{
    g.setColour (Pal::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    g.setColour (Pal::dim);
    g.setFont (Pal::font (10.0f, true));
    auto r = getLocalBounds().reduced (4).removeFromBottom (12);
    const int w = r.getWidth() / 4;
    g.drawText ("PAN " + String (pan.getValue(), 2), r.removeFromLeft (w), Justification::centred);
    g.drawText (String (pitch.getValue(), 1) + " st", r.removeFromLeft (w), Justification::centred);
}

//==============================================================================
SlotPanel::SlotPanel (PulsoProcessor& p) : proc (p), curve (p), mixer (p)
{
    addAndMakeVisible (toggle);
    addAndMakeVisible (curve);
    addChildComponent (mixer);
    toggle.setColour (TextButton::textColourOffId, Pal::accent);
    toggle.setTooltip ("Switch between the slot's VEL CURVE and its mixer");
    toggle.onClick = [this]
    {
        showMixer = ! showMixer;
        curve.setVisible (! showMixer);
        mixer.setVisible (showMixer);
        toggle.setButtonText (showMixer ? "SLOT " + String (slot + 1) + " MIXER" : "VEL CURVE");
    };
}

void SlotPanel::setSlot (int s)
{
    slot = s;
    curve.setSlot (s);
    mixer.setSlot (s);
    if (showMixer) toggle.setButtonText ("SLOT " + String (slot + 1) + " MIXER");
}

void SlotPanel::resized()
{
    auto r = getLocalBounds();
    toggle.setBounds (r.removeFromTop (20));
    r.removeFromTop (3);
    curve.setBounds (r);
    mixer.setBounds (r);
}

void SlotPanel::paint (Graphics&) {}
