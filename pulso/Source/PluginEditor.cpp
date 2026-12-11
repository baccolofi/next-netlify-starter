#include "PluginEditor.h"
#include "ui/Popups.h"

using namespace juce;

//==============================================================================
// ParamChip
ParamChip::ParamChip (PulsoProcessor& p, const String& t) : proc (p), title (t) {}

void ParamChip::setParameter (const String& id)
{
    attachment.reset();
    param = proc.apvts.getParameter (id);
    if (param == nullptr) return;
    attachment = std::make_unique<ParameterAttachment> (*param, [this] (float v) { value = v; repaint(); });
    attachment->sendInitialUpdate();
}

void ParamChip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (Pal::bg);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Pal::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    g.setColour (Pal::dim);
    g.setFont (Pal::font (10.0f, true));
    g.drawText (title, r.withHeight (18.0f), Justification::centred);
    if (param == nullptr) return;

    String text;
    Colour col = Pal::text;
    if (dynamic_cast<AudioParameterBool*> (param) != nullptr)
    {
        const bool on = value > 0.5f;
        text = on ? "ON" : "OFF";
        col = on ? Pal::accent : Pal::dim;
    }
    else if (dynamic_cast<AudioParameterChoice*> (param) != nullptr)
    {
        text = param->getCurrentValueAsText();
        col = Pal::accent;
    }
    else
    {
        auto bar = r.reduced (8.0f, 0.0f).withTrimmedTop (22.0f).withHeight (r.getHeight() - 30.0f);
        g.setColour (Pal::accent.withAlpha (0.25f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * param->convertTo0to1 (value)), 3.0f);
        const float v = value;
        text = v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String ((int) std::round (v)) + " Hz";
    }
    g.setColour (col);
    g.setFont (Pal::font (15.0f, true));
    g.drawText (text, r.withTrimmedTop (18.0f), Justification::centred);
}

void ParamChip::mouseDown (const MouseEvent&)
{
    if (onClickOverride) { onClickOverride(); return; }
    if (param == nullptr || attachment == nullptr) return;

    if (auto* c = dynamic_cast<AudioParameterChoice*> (param))
    {
        PopupMenu m;
        for (int i = 0; i < c->choices.size(); ++i)
            m.addItem (i + 1, c->choices[i], true, i == c->getIndex());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this),
                         [safe = Component::SafePointer<ParamChip> (this)] (int res)
                         {
                             if (safe != nullptr && res > 0 && safe->attachment != nullptr)
                                 safe->attachment->setValueAsCompleteGesture ((float) (res - 1));
                         });
    }
    else if (dynamic_cast<AudioParameterBool*> (param) != nullptr)
    {
        attachment->setValueAsCompleteGesture (value > 0.5f ? 0.0f : 1.0f);
    }
    else
    {
        dragStart = param->convertTo0to1 (value);
        attachment->beginGesture();
    }
}

void ParamChip::mouseDrag (const MouseEvent& e)
{
    if (onClickOverride || param == nullptr || attachment == nullptr) return;
    if (dynamic_cast<AudioParameterChoice*> (param) || dynamic_cast<AudioParameterBool*> (param)) return;
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const float n = jlimit (0.0f, 1.0f, dragStart + fine * (float) e.getDistanceFromDragStartX() / 160.0f);
    attachment->setValueAsPartOfGesture (param->convertFrom0to1 (n));
}

void ParamChip::mouseUp (const MouseEvent&)
{
    if (onClickOverride || param == nullptr || attachment == nullptr) return;
    if (dynamic_cast<AudioParameterChoice*> (param) || dynamic_cast<AudioParameterBool*> (param)) return;
    attachment->endGesture();
}

void ParamChip::mouseDoubleClick (const MouseEvent&)
{
    if (onClickOverride || param == nullptr || attachment == nullptr) return;
    if (dynamic_cast<AudioParameterChoice*> (param) || dynamic_cast<AudioParameterBool*> (param)) return;
    attachment->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
}

//==============================================================================
// FocusKnob
FocusKnob::FocusKnob (PulsoProcessor& p) : Slider (RotaryHorizontalVerticalDrag, NoTextBox), proc (p)
{
    setTooltip ("FOCUS (STUDIO): keeps only hits whose colour (low/dark -> high/bright) falls inside the range. "
                "Click to switch on/off, drag to move the range, scroll to widen/narrow it.");
}

void FocusKnob::paint (Graphics& g)
{
    const bool on = proc.apvts.getRawParameterValue (pid::focusOn)->load() > 0.5f;
    const bool studio = proc.apvts.getRawParameterValue (pid::mode)->load() > 0.5f;
    const float pos = (float) valueToProportionOfLength (getValue());
    const float wid = proc.apvts.getRawParameterValue (pid::focusWidth)->load();
    const auto rp = getRotaryParameters();

    auto bounds = getLocalBounds().toFloat().reduced (6.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float thick = jmax (3.0f, radius * 0.14f);
    const float arcR = radius - thick * 0.5f;

    g.setColour (Pal::panel2);
    g.fillEllipse (Rectangle<float> (radius * 1.38f, radius * 1.38f).withCentre (c));
    g.setColour (Pal::line);
    g.drawEllipse (Rectangle<float> (radius * 1.38f, radius * 1.38f).withCentre (c), 1.0f);

    const int segs = 48;
    for (int i = 0; i < segs; ++i)
    {
        const float t0 = (float) i / segs, t1 = (float) (i + 1) / segs, tm = 0.5f * (t0 + t1);
        const bool in = std::abs (tm - pos) <= wid * 0.5f;
        Path seg;
        seg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f,
                           rp.startAngleRadians + t0 * (rp.endAngleRadians - rp.startAngleRadians),
                           rp.startAngleRadians + t1 * (rp.endAngleRadians - rp.startAngleRadians), true);
        const float alpha = ! on ? 0.15f : (in ? (studio ? 1.0f : 0.45f) : 0.12f);
        g.setColour (Pal::focusColour (tm).withAlpha (alpha));
        g.strokePath (seg, PathStrokeType (in && on ? thick * 1.25f : thick * 0.7f));
    }

    const float a = rp.startAngleRadians + pos * (rp.endAngleRadians - rp.startAngleRadians);
    const float pr = radius * 0.62f;
    g.setColour (on ? Pal::text : Pal::dim);
    g.drawLine (c.x + pr * 0.35f * std::sin (a), c.y - pr * 0.35f * std::cos (a),
                c.x + pr * std::sin (a), c.y - pr * std::cos (a), 2.2f);
}

void FocusKnob::mouseUp (const MouseEvent& e)
{
    Slider::mouseUp (e);
    if (! e.mouseWasDraggedSinceMouseDown())
        if (auto* p = proc.apvts.getParameter (pid::focusOn))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
            p->endChangeGesture();
            repaint();
        }
}

void FocusKnob::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    if (auto* p = proc.apvts.getParameter (pid::focusWidth))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (jlimit (0.0f, 1.0f, p->getValue() + w.deltaY * 0.12f));
        p->endChangeGesture();
        repaint();
    }
}

//==============================================================================
// LevelMeter
void LevelMeter::setLevels (float in, float out)
{
    const float v[2] = { in, out };
    for (int i = 0; i < 2; ++i)
    {
        levels[i] = jmax (v[i], levels[i] * 0.86f);
        holds[i] = jmax (v[i], holds[i] * 0.985f);
    }
    repaint();
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto labels = r.removeFromBottom (14.0f);
    const float bw = (r.getWidth() - 6.0f) / 2.0f;
    auto toY = [&] (float lin)
    {
        const float db = Decibels::gainToDecibels (lin, -60.0f);
        return r.getBottom() - r.getHeight() * jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
    };

    for (int i = 0; i < 2; ++i)
    {
        auto bar = Rectangle<float> (r.getX() + (float) i * (bw + 6.0f), r.getY(), bw, r.getHeight());
        g.setColour (Pal::bg);
        g.fillRoundedRectangle (bar, 2.0f);
        const float y = toY (levels[i]);
        g.setGradientFill (ColourGradient (Pal::reject, 0, r.getY(), Pal::accent, 0, r.getBottom(), false));
        g.fillRect (bar.withTop (y));
        g.setColour (holds[i] > 1.0f ? Pal::reject : Pal::hit);
        g.fillRect (bar.getX(), toY (holds[i]), bw, 2.0f);
        g.setColour (Pal::dim);
        g.setFont (Pal::font (10.0f, true));
        g.drawText (i == 0 ? "IN" : "OUT", Rectangle<float> (bar.getX() - 4, labels.getY(), bw + 8, 14), Justification::centred);
    }
}

//==============================================================================
// Editor
PulsoEditor::PulsoEditor (PulsoProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      matrix (p), slotPanel (p),
      rrModeChip (p, "RR MODE"), rrResetChip (p, "RR RESET"), mapChip (p, "AUTO MAP"), trimChip (p, "TRIM"),
      hpfChip (p, "DETECT HPF"), lpfChip (p, "DETECT LPF"), phaseChip (p, "PHASE"), artChip (p, "ARTICULATION"),
      scope (p), focusK (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.painter = [this] (Graphics& g) { paintContent (g); };

    // ---- header ----
    content.addAndMakeVisible (nameEditor);
    nameEditor.setJustification (Justification::centred);
    nameEditor.setFont (Pal::font (14.0f, true));
    nameEditor.setText (proc.getInstanceName(), false);
    nameEditor.setTooltip ("Instance NAME (used by LINK in other instances). Press Enter to apply.");
    auto applyName = [this] { proc.setInstanceName (nameEditor.getText()); nameEditor.setText (proc.getInstanceName(), false); };
    nameEditor.onReturnKey = applyName;
    nameEditor.onFocusLost = applyName;

    for (auto* b : { &liveBtn, &studioBtn, &linkBtn, &artBtn, &midiBtn, &samplesBtn })
    {
        content.addAndMakeVisible (*b);
        b->setColour (TextButton::buttonOnColourId, Pal::accent);
        b->setColour (TextButton::textColourOffId, Pal::text);
    }
    liveBtn.setTooltip ("LIVE: ~4.2 ms latency for playing through. FOCUS and LINK are inactive.");
    studioBtn.setTooltip ("STUDIO: 60 ms look-ahead (compensated by the DAW). Enables FOCUS and LINK.");
    linkBtn.setTooltip ("LINK: use other Pulso instances (e.g. KICK, TOM 1) as bleed references. STUDIO only.");
    samplesBtn.setTooltip ("Load files / folder into the selected slot, clear it or locate missing files.");

    modeAtt = std::make_unique<ParameterAttachment> (*proc.apvts.getParameter (pid::mode), [this] (float v)
    {
        liveBtn.setToggleState (v < 0.5f, dontSendNotification);
        studioBtn.setToggleState (v >= 0.5f, dontSendNotification);
        focusK.repaint();
    });
    modeAtt->sendInitialUpdate();
    liveBtn.onClick   = [this] { modeAtt->setValueAsCompleteGesture (0.0f); };
    studioBtn.onClick = [this] { modeAtt->setValueAsCompleteGesture (1.0f); };
    linkBtn.onClick   = [this] { showLinkMenu(); };
    samplesBtn.onClick= [this] { showSamplesMenu(); };
    midiBtn.onClick   = [this] { showCallOut (std::make_unique<MidiPanel> (proc), midiBtn); };
    artBtn.onClick    = [this] { showCallOut (std::make_unique<ArticulationPanel> (proc), artBtn); };

    content.addAndMakeVisible (scaleBox);
    scaleBox.addItemList ({ "75%", "100%", "125%", "150%" }, 1);
    scaleBox.setSelectedId (2, dontSendNotification);
    scaleBox.onChange = [this]
    {
        const float s[] = { 0.75f, 1.0f, 1.25f, 1.5f };
        setScale (s[jlimit (0, 3, scaleBox.getSelectedId() - 1)]);
    };

    // ---- strip ----
    content.addAndMakeVisible (matrix);
    for (int s = 0; s < kNumSlots; ++s)
    {
        auto* b = slotBtns.add (new TextButton (String (s + 1)));
        content.addAndMakeVisible (b);
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonOnColourId, Pal::accent);
        b->setTooltip ("Edit slot " + String (s + 1));
        b->onClick = [this, s] { selectSlot (s); };
    }
    content.addAndMakeVisible (slotPanel);

    rrModeChip.setParameter (pid::rrMode);
    rrResetChip.setParameter (pid::rrReset);
    trimChip.setParameter (pid::trim);
    hpfChip.setParameter (pid::hpf);
    lpfChip.setParameter (pid::lpf);
    phaseChip.setParameter (pid::phase);
    artChip.setParameter (pid::artMode);
    artChip.onClickOverride = [this] { showCallOut (std::make_unique<ArticulationPanel> (proc), artChip); };

    rrModeChip.setTooltip ("CYCLE plays round robins in order, RANDOM picks freely, NOREP avoids immediate repeats.");
    rrResetChip.setTooltip ("OFF continues the sequence, HOST restarts on transport start, TIMEOUT restarts after 1 s of silence.");
    mapChip.setTooltip ("How loose (untagged) files are arranged on load: AUTO V favours velocity layers, AUTO R favours round robins. "
                        "Files tagged _v01_rr01 are placed by their tags.");
    trimChip.setTooltip ("Skip leading silence of samples at playback.");
    hpfChip.setTooltip ("High-pass on the detection signal only (24 Hz - 2 kHz). Drag horizontally, double-click resets.");
    lpfChip.setTooltip ("Low-pass on the detection signal only (1 - 20 kHz). Drag horizontally, double-click resets.");
    phaseChip.setTooltip ("Invert the polarity of the triggered samples.");
    artChip.setTooltip ("How slots are chosen: ART OFF layers every slot, ART VEL picks a slot by strength, ART DAW by automation.");

    for (auto* c : { &rrModeChip, &rrResetChip, &mapChip, &trimChip, &hpfChip, &lpfChip, &phaseChip, &artChip })
        content.addAndMakeVisible (*c);

    content.addAndMakeVisible (scope);
    scope.onMidiIconClicked = [this] { showCallOut (std::make_unique<MidiPanel> (proc), scope); };

    // ---- knobs ----
    auto addKnob = [this] (Slider& s, const String& name, const String& id, const String& tip)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s.setTooltip (tip);
        content.addAndMakeVisible (s);
        Knob k;
        k.slider = &s;
        k.name = name;
        k.param = proc.apvts.getParameter (id);
        k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
        auto* prm = proc.apvts.getParameter (id);
        s.setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
        s.onValueChange = [this] { content.repaint (0, 600, baseW, 50); };
        knobs.push_back (std::move (k));
    };

    addKnob (inputK, "INPUT", pid::input, "INPUT gain (-24..+24 dB). Affects detection and the dry signal.");
    addKnob (thresholdK, "THRESHOLD", pid::threshold, "Sensitivity: higher = more sensitive (catches ghost notes), lower = stricter.");
    {
        content.addAndMakeVisible (focusK);
        focusAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, pid::focusPos, focusK);
        Knob k;
        k.slider = &focusK;
        k.name = "FOCUS";
        knobs.push_back (std::move (k));
    }
    addKnob (holdK, "HOLD", pid::hold, "HOLD (8-250 ms): lockout after a hit, avoids double triggers. Shaded red in the scope.");
    addKnob (levelingK, "LEVELING", pid::leveling, "LEVELING: evens out the triggered dynamics (0% keeps every accent).");
    addKnob (mixK, "MIX", pid::mix, "MIX: 0% = dry input, 100% = replacement only.");
    addKnob (outputK, "OUTPUT", pid::output, "OUTPUT level (-24..+12 dB).");
    content.addAndMakeVisible (meter);

    selectSlot (0);
    setSize (baseW, baseH);
    startTimerHz (30);
}

PulsoEditor::~PulsoEditor()
{
    setLookAndFeel (nullptr);
}

void PulsoEditor::setScale (float s)
{
    scale = s;
    content.setTransform (AffineTransform::scale (s));
    setSize ((int) std::round (baseW * s), (int) std::round (baseH * s));
}

void PulsoEditor::selectSlot (int s)
{
    selectedSlot = s;
    for (int i = 0; i < slotBtns.size(); ++i)
        slotBtns[i]->setToggleState (i == s, dontSendNotification);
    matrix.setSlot (s);
    slotPanel.setSlot (s);
    mapChip.setParameter (pid::slot (s, "map"));
}

void PulsoEditor::showCallOut (std::unique_ptr<Component> comp, Component& target)
{
    comp->setLookAndFeel (&look);
    auto& box = CallOutBox::launchAsynchronously (std::move (comp), target.getScreenBounds(), nullptr);
    box.setLookAndFeel (&look);
}

void PulsoEditor::showSamplesMenu()
{
    const int s = selectedSlot;
    auto content_ = proc.getSlotContent (s);
    PopupMenu m;
    m.addSectionHeader ("SLOT " + String (s + 1));
    m.addItem (1, "Load files...");
    m.addItem (2, "Load folder...");
    m.addItem (3, "Clear slot", content_ != nullptr);
    m.addItem (4, "Locate missing files...", content_ != nullptr && content_->numMissing() > 0);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&samplesBtn),
                     [this, s, safe = Component::SafePointer<PulsoEditor> (this)] (int res)
    {
        if (safe == nullptr || res == 0) return;
        if (res == 3) { proc.clearSlot (s); return; }

        const bool folder = res != 1;
        chooser = std::make_unique<FileChooser> (res == 4 ? "Folder to search for missing samples" : "Load samples into slot " + String (s + 1),
                                                 File(), folder ? String() : String ("*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg"));
        const int chooserFlags = FileBrowserComponent::openMode
                        | (folder ? FileBrowserComponent::canSelectDirectories
                                  : FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems);

        chooser->launchAsync (chooserFlags, [this, s, res] (const FileChooser& fc)
        {
            auto results = fc.getResults();
            if (results.isEmpty()) return;

            if (res == 4) { proc.relocateMissing (s, results.getFirst()); return; }

            Array<File> files;
            for (auto& f : results)
            {
                if (f.isDirectory())
                {
                    for (auto& child : f.findChildFiles (File::findFiles, true))
                        if (SampleLibrary::isSupportedAudioFile (child)) files.add (child);
                }
                else files.add (f);
            }
            files.sort();
            proc.loadFilesAsync (s, files);
        });
    });
}

void PulsoEditor::showLinkMenu()
{
    const bool linkOn = proc.apvts.getRawParameterValue (pid::linkOn)->load() > 0.5f;
    const auto others = LinkHub::get().getOtherNames (proc.getEndpointId());
    const auto current = proc.getLinkSources();

    PopupMenu m;
    m.addSectionHeader ("LINK - bleed references (STUDIO only)");
    m.addItem (1, "Link enabled", true, linkOn);
    m.addSeparator();
    if (others.isEmpty())
        m.addItem (-1, "No other Pulso instances found", false);
    for (int i = 0; i < others.size(); ++i)
        m.addItem (100 + i, others[i], true, current.contains (others[i]));
    m.addSeparator();
    m.addItem (2, "NONE (clear sources)", ! current.isEmpty());

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&linkBtn),
                     [this, others, safe = Component::SafePointer<PulsoEditor> (this)] (int res)
    {
        if (safe == nullptr || res == 0) return;
        if (res == 1)
        {
            auto* p = proc.apvts.getParameter (pid::linkOn);
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
            p->endChangeGesture();
        }
        else if (res == 2) proc.setLinkSources ({});
        else if (res >= 100)
        {
            auto src = proc.getLinkSources();
            const auto name = others[res - 100];
            if (src.contains (name)) src.removeString (name); else src.add (name);
            proc.setLinkSources (src);
        }
    });
}

void PulsoEditor::timerCallback()
{
    meter.setLevels (proc.inputPeak.load(), proc.outputPeak.load());

    for (int s = 0; s < kNumSlots; ++s)
    {
        const int f = proc.slotFlash[(size_t) s].load();
        if (f != lastFlash[(size_t) s]) { lastFlash[(size_t) s] = f; flashGlow[(size_t) s] = 1.0f; }
        flashGlow[(size_t) s] *= 0.8f;

        const bool loaded = proc.getSlotContent (s) != nullptr;
        const bool muted = proc.apvts.getRawParameterValue (pid::slot (s, "mute"))->load() > 0.5f;
        auto base = muted ? Pal::reject.withAlpha (0.7f) : (loaded ? Pal::text : Pal::dim);
        slotBtns[s]->setColour (TextButton::textColourOffId, base.interpolatedWith (Pal::hit, flashGlow[(size_t) s]));
        slotBtns[s]->setColour (TextButton::buttonOnColourId, (muted ? Pal::reject : Pal::accent).interpolatedWith (Pal::hit, flashGlow[(size_t) s]));
        slotBtns[s]->repaint();
    }

    String linkText = "LINK";
    Colour linkCol = Pal::dim;
    switch (proc.getLinkStatus())
    {
        case PulsoProcessor::LinkStatus::off:    linkText = "LINK OFF";  linkCol = Pal::dim; break;
        case PulsoProcessor::LinkStatus::none:   linkText = "LINK NONE"; linkCol = Pal::text; break;
        case PulsoProcessor::LinkStatus::active: linkText = "LINK ON";   linkCol = Pal::accent; break;
        case PulsoProcessor::LinkStatus::wait:   linkText = "LINK WAIT"; linkCol = Pal::hit; break;
    }
    linkBtn.setButtonText (linkText);
    linkBtn.setColour (TextButton::textColourOffId, linkCol);

    const bool midiOn = proc.apvts.getRawParameterValue (pid::midiOut)->load() > 0.5f;
    midiBtn.setToggleState (midiOn, dontSendNotification);
    focusK.repaint();
}

void PulsoEditor::paint (Graphics& g)
{
    g.fillAll (Pal::bg);
}

void PulsoEditor::paintContent (Graphics& g)
{
    g.fillAll (Pal::bg);

    // header
    auto header = Rectangle<float> (0, 0, (float) baseW, 56);
    g.setGradientFill (ColourGradient (Pal::panel2, 0, 0, Pal::panel, 0, 56, false));
    g.fillRect (header);
    g.setColour (Pal::line);
    g.drawHorizontalLine (56, 0.0f, (float) baseW);

    // logo: a pulse glyph + wordmark
    Path pulse;
    pulse.startNewSubPath (18, 30);
    pulse.lineTo (28, 30); pulse.lineTo (33, 14); pulse.lineTo (39, 44); pulse.lineTo (44, 24); pulse.lineTo (48, 30); pulse.lineTo (56, 30);
    g.setColour (Pal::accent);
    g.strokePath (pulse, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setFont (Pal::font (28.0f, true));
    g.drawText ("PULSO", 64, 8, 120, 30, Justification::centredLeft);
    g.setColour (Pal::dim);
    g.setFont (Pal::font (11.0f));
    g.drawText ("drum re-trigger  v0.1", 65, 34, 160, 14, Justification::centredLeft);

    // panels
    g.setColour (Pal::panel);
    g.fillRoundedRectangle (8, 62, (float) baseW - 16, 158, 6.0f);
    g.fillRoundedRectangle (8, 462, (float) baseW - 16, 182, 6.0f);

    // knob labels and values
    for (auto& k : knobs)
    {
        if (k.slider == nullptr) continue;
        const bool inactive = (k.slider == &focusK)
                              && (proc.apvts.getRawParameterValue (pid::focusOn)->load() < 0.5f
                                  || proc.apvts.getRawParameterValue (pid::mode)->load() < 0.5f);
        g.setColour (inactive ? Pal::dim : Pal::text);
        g.setFont (Pal::font (12.0f, true));
        g.drawText (k.name, k.area.getX(), 602, k.area.getWidth(), 16, Justification::centred);

        String v;
        if (k.slider == &focusK)
            v = proc.apvts.getRawParameterValue (pid::mode)->load() < 0.5f ? "STUDIO only"
              : (inactive ? "off" : "w " + String (proc.apvts.getRawParameterValue (pid::focusWidth)->load(), 2));
        else
            v = (k.slider->getTextFromValue (k.slider->getValue()) + " " + (k.param != nullptr ? k.param->getLabel() : String())).trim();
        g.setColour (Pal::dim);
        g.setFont (Pal::font (11.0f));
        g.drawText (v, k.area.getX(), 618, k.area.getWidth(), 14, Justification::centred);
    }

}

void PulsoEditor::resized()
{
    content.setBounds (0, 0, baseW, baseH);

    // header
    nameEditor.setBounds (250, 15, 170, 26);
    int x = 450;
    for (auto* b : { &liveBtn, &studioBtn })
    {
        b->setBounds (x, 15, 70, 26);
        x += 72;
    }
    x += 16;
    for (auto* b : { &linkBtn, &artBtn, &midiBtn, &samplesBtn })
    {
        b->setBounds (x, 15, b == &linkBtn ? 96 : 84, 26);
        x += (b == &linkBtn ? 96 : 84) + 6;
    }
    scaleBox.setBounds (baseW - 70, 618, 60, 22);

    // strip
    matrix.setBounds (18, 68, 300, 122);
    for (int i = 0; i < slotBtns.size(); ++i)
        slotBtns[i]->setBounds (18 + i * 75, 194, 72, 20);
    slotPanel.setBounds (330, 68, 210, 146);

    const int chipX = 552, chipW = (baseW - 18 - chipX) / 4, chipH = 72;
    ParamChip* chips[] = { &rrModeChip, &rrResetChip, &mapChip, &trimChip, &hpfChip, &lpfChip, &phaseChip, &artChip };
    for (int i = 0; i < 8; ++i)
        chips[i]->setBounds (chipX + (i % 4) * chipW, 68 + (i / 4) * (chipH + 2), chipW - 4, chipH);

    // scope
    scope.setBounds (8, 228, baseW - 16, 226);

    // knob row
    const int kw = 124, kx0 = 24;
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i].area = { kx0 + (int) i * (kw + 8), 474, kw, 128 };
        knobs[i].slider->setBounds (knobs[i].area.reduced (10, 4));
    }
    meter.setBounds (baseW - 64, 474, 44, 136);
}
