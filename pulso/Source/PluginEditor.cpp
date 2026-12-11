#include "PluginEditor.h"
#include "ui/Popups.h"

using namespace juce;

namespace
{
    // reference layout (logical pixels; the whole UI scales with the window)
    constexpr int headerH = 100, stripY = 100, stripH = 96, scopeY = 196, knobY = 408;
}

//==============================================================================
// ParamBox
ParamBox::ParamBox (PulsoProcessor& p, const String& t) : proc (p), title (t) {}

void ParamBox::setParameter (const String& id)
{
    attachment.reset();
    param = proc.apvts.getParameter (id);
    if (param == nullptr) return;
    attachment = std::make_unique<ParameterAttachment> (*param, [this] (float v) { value = v; repaint(); });
    attachment->sendInitialUpdate();
}

bool ParamBox::isFrequency() const
{
    return param != nullptr && dynamic_cast<AudioParameterChoice*> (param) == nullptr
                            && dynamic_cast<AudioParameterBool*> (param) == nullptr;
}

void ParamBox::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Colours::black);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Pal::blueLine);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    g.setColour (Pal::blueLabel);
    g.setFont (Pal::font (12.0f));
    g.drawText (title, r.withHeight (16.0f).translated (0, 2), Justification::centred);

    auto valueArea = r.withTrimmedTop (16.0f).reduced (8.0f, 3.0f);

    if (customPaint) { customPaint (g, valueArea); return; }

    if (isFrequency())
    {
        auto bar = valueArea.withSizeKeepingCentre (valueArea.getWidth(), 14.0f);
        g.setColour (Pal::blueBar);
        g.fillRect (bar.withWidth (jmax (2.0f, bar.getWidth() * param->convertTo0to1 (value))));
        const String txt = value >= 1000.0f ? String (value / 1000.0f, 1) + "kHz" : String ((int) std::round (value)) + "Hz";
        g.setColour (Colours::white.withAlpha (0.92f));
        g.setFont (Pal::font (12.0f, true));
        g.drawText (txt, bar, Justification::centred);
        return;
    }

    String txt = valueText ? valueText() : String();
    if (txt.isEmpty() && param != nullptr)
        txt = dynamic_cast<AudioParameterBool*> (param) != nullptr ? (value > 0.5f ? "ON" : "OFF")
                                                                   : param->getCurrentValueAsText();
    g.setColour (Pal::blueValue);
    g.setFont (Pal::font (19.0f, true));
    g.drawFittedText (txt, valueArea.toNearestInt(), Justification::centred, 1, 0.7f);
}

void ParamBox::mouseDown (const MouseEvent&)
{
    if (onClick) { onClick(); return; }
    if (param == nullptr || attachment == nullptr) return;

    if (auto* c = dynamic_cast<AudioParameterChoice*> (param))
    {
        PopupMenu m;
        for (int i = 0; i < c->choices.size(); ++i)
            m.addItem (i + 1, c->choices[i], true, i == c->getIndex());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this),
                         [safe = Component::SafePointer<ParamBox> (this)] (int res)
                         {
                             if (safe != nullptr && res > 0 && safe->attachment != nullptr)
                                 safe->attachment->setValueAsCompleteGesture ((float) (res - 1));
                         });
    }
    else if (dynamic_cast<AudioParameterBool*> (param) != nullptr)
        attachment->setValueAsCompleteGesture (value > 0.5f ? 0.0f : 1.0f);
    else
    {
        dragStart = param->convertTo0to1 (value);
        attachment->beginGesture();
    }
}

void ParamBox::mouseDrag (const MouseEvent& e)
{
    if (onClick || ! isFrequency() || attachment == nullptr) return;
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const float n = jlimit (0.0f, 1.0f, dragStart + fine * (float) e.getDistanceFromDragStartX() / (float) jmax (40, getWidth()));
    attachment->setValueAsPartOfGesture (param->convertFrom0to1 (n));
}

void ParamBox::mouseUp (const MouseEvent&)
{
    if (onClick || ! isFrequency() || attachment == nullptr) return;
    attachment->endGesture();
}

void ParamBox::mouseDoubleClick (const MouseEvent&)
{
    if (onClick || ! isFrequency() || attachment == nullptr) return;
    attachment->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
}

//==============================================================================
// FocusKnob
FocusKnob::FocusKnob (PulsoProcessor& p) : Slider (RotaryHorizontalVerticalDrag, NoTextBox), proc (p)
{
    setTooltip ("FOCUS (STUDIO): keeps only the hits whose colour falls inside the selected range. "
                "Click the knob to switch it on/off, drag to move the range, scroll up/down to widen/narrow it.");
}

void FocusKnob::paint (Graphics& g)
{
    const bool on = proc.apvts.getRawParameterValue (pid::focusOn)->load() > 0.5f;
    const bool studio = proc.apvts.getRawParameterValue (pid::mode)->load() > 0.5f;
    const bool active = on && studio;
    const float pos = (float) valueToProportionOfLength (getValue());
    const float wid = proc.apvts.getRawParameterValue (pid::focusWidth)->load();
    const auto rp = getRotaryParameters();

    auto bounds = getLocalBounds().toFloat().reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float thick = jmax (3.0f, radius * 0.075f);
    const float r = radius - thick * 0.5f;
    auto angle = [&] (float t) { return rp.startAngleRadians + t * (rp.endAngleRadians - rp.startAngleRadians); };

    Path track;
    track.addCentredArc (c.x, c.y, r, r, 0.0f, rp.startAngleRadians, rp.endAngleRadians, true);
    g.setColour (Pal::ring.withAlpha (active ? 1.0f : 0.7f));
    g.strokePath (track, PathStrokeType (1.2f));

    // selected colour range
    const float t0 = jmax (0.0f, pos - wid * 0.5f), t1 = jmin (1.0f, pos + wid * 0.5f);
    const int segs = 40;
    for (int i = 0; i < segs; ++i)
    {
        const float a0 = t0 + (t1 - t0) * (float) i / segs, a1 = t0 + (t1 - t0) * (float) (i + 1) / segs;
        Path seg;
        seg.addCentredArc (c.x, c.y, r, r, 0.0f, angle (a0), angle (a1), true);
        g.setColour (active ? Pal::focusColour (0.5f * (a0 + a1)).withAlpha (0.9f) : Pal::redDim.withAlpha (0.8f));
        g.strokePath (seg, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::butt));
    }

    const float a = angle (pos);
    const float p0 = radius * 0.22f, p1 = radius * 0.60f;
    g.setColour (active ? Pal::focusColour (pos) : Pal::redDim);
    g.drawLine (c.x + p0 * std::sin (a), c.y - p0 * std::cos (a), c.x + p1 * std::sin (a), c.y - p1 * std::cos (a), 1.6f);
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
// LedMeter
void LedMeter::setLevels (float in, float out)
{
    const float v[2] = { in, out };
    for (int i = 0; i < 2; ++i)
    {
        levels[i] = jmax (v[i], levels[i] * 0.86f);
        holds[i]  = jmax (v[i], holds[i] * 0.99f);
    }
    repaint();
}

void LedMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto labels = r.removeFromBottom (16.0f);
    const float bw = 11.0f, gap = (r.getWidth() - 2.0f * bw);
    const int segs = 36;
    const float segH = r.getHeight() / (float) segs;

    auto norm = [] (float lin) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (lin, -60.0f) + 60.0f) / 63.0f); };

    for (int m = 0; m < 2; ++m)
    {
        const float x = r.getX() + (float) m * (bw + gap);
        const int lit = (int) std::round (norm (levels[m]) * segs);
        const int peakSeg = (int) std::round (norm (holds[m]) * segs);
        for (int s = 0; s < segs; ++s)
        {
            const float y = r.getBottom() - (float) (s + 1) * segH;
            const float frac = (float) s / segs;
            Colour c = frac < 0.72f ? Pal::ledGreen : (frac < 0.9f ? Pal::ledYellow : Pal::red);
            g.setColour (s < lit ? c : c.withAlpha (0.12f));
            g.fillRect (x, y + 0.6f, bw, segH - 1.2f);
            if (s == peakSeg - 1 && peakSeg > 0)
            {
                g.setColour (Pal::ledYellow);
                g.fillRect (x, y, bw, 2.0f);
            }
        }
        g.setColour (Pal::text.withAlpha (0.85f));
        g.setFont (Pal::font (12.0f, true));
        g.drawText (m == 0 ? "I" : "O", Rectangle<float> (x - 4, labels.getY() + 2, bw + 8, 14), Justification::centred);
    }
}

//==============================================================================
// Editor
PulsoEditor::PulsoEditor (PulsoProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      matrix (p), slotPanel (p),
      rrModeBox (p, "RR MODE"), rrResetBox (p, "RR RESET"), phaseBox (p, "PHASE"), linkBox (p, "LINK"),
      hpfBox (p, "HPF"), lpfBox (p, "LPF"), waveBox (p, "WAVE"), nameBox (p, "NAME"),
      scope (p), focusK (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.painter = [this] (Graphics& g) { paintContent (g); };
    tooltips.setMillisecondsBeforeTipAppears (1 << 30);   // help off until "?" is enabled

    // ---------------- header ----------------
    content.addAndMakeVisible (presetPill);
    presetPill.getProperties().set ("textOnly", true);
    presetPill.setColour (TextButton::textColourOffId, Pal::gold);
    presetPill.onClick = [this] { showPresetMenu(); };
    presetPill.setTooltip ("Presets: open, save, save as. An asterisk marks unsaved changes.");

    for (auto* b : { &liveBtn, &linkBtn, &extraBtn, &samplesBtn })
    {
        content.addAndMakeVisible (*b);
        b->getProperties().set ("textOnly", true);
        b->setColour (TextButton::textColourOffId, Pal::gold);
    }
    liveBtn.setTooltip ("LIVE: ~4.2 ms latency for playing through the plug-in. Off = STUDIO (look-ahead, FOCUS and LINK available).");
    linkBtn.setTooltip ("LINK: choose other instances (by NAME) as bleed references. STUDIO only.");
    extraBtn.setTooltip ("EXTRA: ARTICULATION and MIDI OUT.");
    samplesBtn.setTooltip ("SAMPLES: load files or a folder into the selected slot, clear it or locate missing files.");
    liveBtn.onClick    = [this] { setParamValue (pid::mode, proc.apvts.getRawParameterValue (pid::mode)->load() > 0.5f ? 0.0f : 1.0f); };
    linkBtn.onClick    = [this] { showLinkMenu (linkBtn); };
    extraBtn.onClick   = [this] { showExtraMenu(); };
    samplesBtn.onClick = [this] { showSamplesMenu (samplesBtn); };

    // ---------------- strip ----------------
    content.addAndMakeVisible (matrix);

    for (auto* b : { &trimBtn, &artBtn, &typeBtn, &vBtn, &rBtn })
    {
        content.addAndMakeVisible (*b);
        b->getProperties().set ("outline", (int64) Pal::redDim.getARGB());
        b->setColour (TextButton::textColourOffId, Pal::red);
    }
    trimBtn.setTooltip ("TRIM: skip the leading silence of loose samples at playback.");
    artBtn.setTooltip ("ART: how the four slots are chosen (OFF = layered, VEL = by strength, DAW = by automation).");
    typeBtn.setTooltip ("Content of the selected slot. Click to load / clear / locate.");
    vBtn.setTooltip ("AUTO mapping priority V: favour velocity layers when loading untagged files.");
    rBtn.setTooltip ("AUTO mapping priority R: favour round-robin variations when loading untagged files.");
    trimBtn.onClick = [this] { setParamValue (pid::trim, proc.apvts.getRawParameterValue (pid::trim)->load() > 0.5f ? 0.0f : 1.0f); };
    artBtn.onClick  = [this] { showArtMenu(); };
    typeBtn.onClick = [this] { showSamplesMenu (typeBtn); };
    vBtn.onClick    = [this] { setParamValue (pid::slot (selectedSlot, "map"), 0.0f); };
    rBtn.onClick    = [this] { setParamValue (pid::slot (selectedSlot, "map"), 1.0f); };

    for (int s = 0; s < kNumSlots; ++s)
    {
        auto* b = slotBtns.add (new SlotButton (String (s + 1)));
        content.addAndMakeVisible (b);
        b->getProperties().set ("outline", (int64) Colour (0xff3a3a3a).getARGB());
        b->getProperties().set ("fillOn", (int64) Pal::redFill.getARGB());
        b->setColour (TextButton::textColourOnId, Colours::white);
        b->setTooltip ("Edit slot " + String (s + 1) + " (double-click to mute)");
        b->onClick = [this, s] { selectSlot (s); };
        b->onDoubleClick = [this, s]
        {
            const String id = pid::slot (s, "mute");
            setParamValue (id, proc.apvts.getRawParameterValue (id)->load() > 0.5f ? 0.0f : 1.0f);
        };
    }
    content.addAndMakeVisible (slotPanel);

    rrModeBox.setParameter (pid::rrMode);
    rrResetBox.setParameter (pid::rrReset);
    phaseBox.setParameter (pid::phase);
    hpfBox.setParameter (pid::hpf);
    lpfBox.setParameter (pid::lpf);

    linkBox.valueText = [this]
    {
        switch (proc.getLinkStatus())
        {
            case PulsoProcessor::LinkStatus::active: return String ("ON");
            case PulsoProcessor::LinkStatus::wait:   return String ("WAIT");
            case PulsoProcessor::LinkStatus::none:   return String ("NONE");
            case PulsoProcessor::LinkStatus::off:
            default:                                 return String ("OFF");
        }
    };
    linkBox.onClick = [this] { showLinkMenu (linkBox); };

    nameBox.valueText = [this] { return proc.getInstanceName(); };
    nameBox.onClick = [this] { editName(); };

    waveBox.onClick = [this] { proc.audition (selectedSlot, jmax (0, proc.lastCell[(size_t) selectedSlot].load())); };
    waveBox.customPaint = [this] (Graphics& g, Rectangle<float> r)
    {
        if (waveEnvelope.empty()) return;
        Path wavePath;
        const float mid = r.getCentreY();
        for (size_t i = 0; i < waveEnvelope.size(); ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (waveEnvelope.size() - 1);
            const float y = mid - waveEnvelope[i] * r.getHeight() * 0.45f * ((i % 2) ? 1.0f : -1.0f);
            if (i == 0) wavePath.startNewSubPath (x, y); else wavePath.lineTo (x, y);
        }
        g.setColour (Pal::blueValue);
        g.strokePath (wavePath, PathStrokeType (1.0f));
    };

    rrModeBox.setTooltip ("RR MODE: CYCLE plays variations in order, RANDOM varies them, NOREP avoids immediate repeats.");
    rrResetBox.setTooltip ("RR RESET: OFF continues the sequence, HOST restarts with the transport, TIMEOUT restarts after a pause.");
    phaseBox.setTooltip ("PHASE: reverse the polarity of the triggered samples. Compare both when blending with the dry track.");
    linkBox.setTooltip ("LINK status: OFF, NONE (no sources), ON, WAIT (references not ready: start playback). Click to choose sources.");
    hpfBox.setTooltip ("HPF on the detection signal only (24 Hz - 2 kHz). Drag horizontally, double-click to reset.");
    lpfBox.setTooltip ("LPF on the detection signal only (1 - 20 kHz). Drag horizontally, double-click to reset.");
    waveBox.setTooltip ("WAVE: the sample that played last in this slot. Click to audition it.");
    nameBox.setTooltip ("NAME of this instance, used by LINK in the other instances. Click to rename.");

    for (auto* b : { &rrModeBox, &rrResetBox, &phaseBox, &linkBox, &hpfBox, &lpfBox, &waveBox, &nameBox })
        content.addAndMakeVisible (*b);

    // ---------------- scope ----------------
    content.addAndMakeVisible (scope);
    scope.onMidiIconClicked = [this] { showCallOut (std::make_unique<MidiPanel> (proc), scope); };

    // ---------------- knob row ----------------
    auto addKnob = [this] (Slider& s, const String& name, const String& id, const String& tip)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        s.setPopupDisplayEnabled (true, true, &content);
        s.setTooltip (tip);
        content.addAndMakeVisible (s);
        auto* prm = proc.apvts.getParameter (id);
        Knob k;
        k.slider = &s;
        k.name = name;
        k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
        if (prm->getLabel().isNotEmpty()) s.setTextValueSuffix (" " + prm->getLabel());
        s.setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
        knobs.push_back (std::move (k));
    };

    addKnob (inputK, "INPUT", pid::input, "INPUT (-24..+24 dB): level entering the plug-in, also changes the dry signal. Set it first.");
    addKnob (thresholdK, "THRESHOLD", pid::threshold, "THRESHOLD: higher values are more sensitive (soft notes), lower values are stricter.");
    {
        focusK.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        content.addAndMakeVisible (focusK);
        Knob k;
        k.slider = &focusK;
        k.name = "FOCUS";
        k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, pid::focusPos, focusK);
        knobs.push_back (std::move (k));
    }
    addKnob (holdK, "HOLD", pid::hold, "HOLD (8-250 ms): prevents several triggers from one hit. Shown in light red on the waveform.");
    addKnob (levelingK, "LEVELING", pid::leveling, "LEVELING: makes the triggered dynamics more even. 0% keeps the performance's accents.");
    addKnob (mixK, "MIX", pid::mix, "MIX: 0% = dry input, 100% = replacement.");
    addKnob (outputK, "OUTPUT", pid::output, "OUTPUT (-24..+12 dB): final level. Match it to the bypassed level.");
    content.addAndMakeVisible (meter);

    content.addAndMakeVisible (helpBtn);
    helpBtn.getProperties().set ("outline", (int64) Pal::goldDim.getARGB());
    helpBtn.getProperties().set ("fillOn", (int64) Pal::goldDim.getARGB());
    helpBtn.setColour (TextButton::textColourOffId, Pal::goldDim);
    helpBtn.setColour (TextButton::textColourOnId, Colours::black);
    helpBtn.setTooltip ("Help: show contextual tooltips");
    helpBtn.onClick = [this]
    {
        helpOn = ! helpOn;
        helpBtn.setToggleState (helpOn, dontSendNotification);
        tooltips.setMillisecondsBeforeTipAppears (helpOn ? 500 : (1 << 30));
    };

    selectSlot (0);

    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.7), (int) (baseH * 0.7), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    setSize ((int) (baseW * 1.1), (int) (baseH * 1.1));
    timerCallback();
    startTimerHz (30);
}

PulsoEditor::~PulsoEditor()
{
    setLookAndFeel (nullptr);
}

void PulsoEditor::setParamValue (const String& id, float v)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

void PulsoEditor::selectSlot (int s)
{
    selectedSlot = s;
    for (int i = 0; i < slotBtns.size(); ++i)
        slotBtns[i]->setToggleState (i == s, dontSendNotification);
    matrix.setSlot (s);
    slotPanel.setSlot (s);
    waveSample = nullptr;
}

void PulsoEditor::showCallOut (std::unique_ptr<Component> comp, Component& target)
{
    comp->setLookAndFeel (&look);
    auto& box = CallOutBox::launchAsynchronously (std::move (comp), target.getScreenBounds(), nullptr);
    box.setLookAndFeel (&look);
}

void PulsoEditor::editName()
{
    nameEditor = std::make_unique<TextEditor>();
    content.addAndMakeVisible (*nameEditor);
    nameEditor->setBounds (nameBox.getBounds().reduced (6, 14).translated (0, 6));
    nameEditor->setJustification (Justification::centred);
    nameEditor->setFont (Pal::font (16.0f, true));
    nameEditor->setText (proc.getInstanceName(), false);
    nameEditor->selectAll();
    nameEditor->grabKeyboardFocus();

    auto close = [safe = Component::SafePointer<PulsoEditor> (this)]
    {
        MessageManager::callAsync ([safe] { if (safe != nullptr) safe->nameEditor.reset(); });
    };
    nameEditor->onReturnKey = [this, close]
    {
        proc.setInstanceName (nameEditor->getText());
        nameBox.repaint();
        close();
    };
    nameEditor->onFocusLost = nameEditor->onReturnKey;
    nameEditor->onEscapeKey = close;
}

void PulsoEditor::showSamplesMenu (Component& target)
{
    const int s = selectedSlot;
    auto c = proc.getSlotContent (s);
    PopupMenu m;
    m.addSectionHeader ("LOAD SAMPLES - SLOT " + String (s + 1));
    m.addItem (1, "Add files...");
    m.addItem (2, "Add folder...");
    m.addItem (3, "Clear slot", c != nullptr);
    m.addItem (4, "Locate files...", c != nullptr && c->numMissing() > 0);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target),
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

void PulsoEditor::showLinkMenu (Component& target)
{
    const bool linkOn = proc.apvts.getRawParameterValue (pid::linkOn)->load() > 0.5f;
    const auto others = LinkHub::get().getOtherNames (proc.getEndpointId());
    const auto current = proc.getLinkSources();

    PopupMenu m;
    m.addSectionHeader ("LINK SOURCES (STUDIO)");
    if (others.isEmpty())
        m.addItem (-1, "No other instances found", false);
    for (int i = 0; i < others.size(); ++i)
        m.addItem (100 + i, others[i], true, current.contains (others[i]));
    m.addSeparator();
    m.addItem (2, "NONE", true, current.isEmpty());
    m.addItem (1, linkOn ? "LINK OFF (bypass suppression)" : "LINK ON", true, false);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target),
                     [this, others, linkOn, safe = Component::SafePointer<PulsoEditor> (this)] (int res)
    {
        if (safe == nullptr || res == 0) return;
        if (res == 1) setParamValue (pid::linkOn, linkOn ? 0.0f : 1.0f);
        else if (res == 2) proc.setLinkSources ({});
        else if (res >= 100)
        {
            auto src = proc.getLinkSources();
            const auto name = others[res - 100];
            if (src.contains (name)) src.removeString (name); else src.add (name);
            proc.setLinkSources (src);
            setParamValue (pid::linkOn, 1.0f);
        }
    });
}

void PulsoEditor::showExtraMenu()
{
    PopupMenu m;
    m.addItem (1, "ARTICULATION");
    m.addItem (2, "MIDI OUT");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&extraBtn),
                     [this, safe = Component::SafePointer<PulsoEditor> (this)] (int res)
    {
        if (safe == nullptr) return;
        if (res == 1) showCallOut (std::make_unique<ArticulationPanel> (proc), extraBtn);
        if (res == 2) showCallOut (std::make_unique<MidiPanel> (proc), extraBtn);
    });
}

void PulsoEditor::showArtMenu()
{
    const int mode = (int) proc.apvts.getRawParameterValue (pid::artMode)->load();
    PopupMenu m;
    for (int i = 0; i < choices::artMode.size(); ++i)
        m.addItem (i + 1, choices::artMode[i], true, i == mode);
    m.addSeparator();
    m.addItem (10, "RANGES / settings...");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&artBtn),
                     [this, safe = Component::SafePointer<PulsoEditor> (this)] (int res)
    {
        if (safe == nullptr || res == 0) return;
        if (res == 10) showCallOut (std::make_unique<ArticulationPanel> (proc), artBtn);
        else setParamValue (pid::artMode, (float) (res - 1));
    });
}

void PulsoEditor::showPresetMenu()
{
    const auto dir = PulsoProcessor::getPresetDirectory();
    auto presets = dir.findChildFiles (File::findFiles, false, "*.pulso");
    presets.sort();

    PopupMenu m;
    m.addItem (1, "OPEN PRESET...");
    m.addItem (2, "SAVE", proc.getPresetFile().existsAsFile());
    m.addItem (3, "SAVE AS...");
    if (! presets.isEmpty())
    {
        m.addSeparator();
        for (int i = 0; i < presets.size(); ++i)
            m.addItem (100 + i, presets[i].getFileNameWithoutExtension(), true, presets[i] == proc.getPresetFile());
    }

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetPill),
                     [this, presets, dir, safe = Component::SafePointer<PulsoEditor> (this)] (int res)
    {
        if (safe == nullptr || res == 0) return;
        if (res >= 100) { proc.loadPreset (presets[res - 100]); selectSlot (selectedSlot); return; }
        if (res == 2)   { proc.savePreset (proc.getPresetFile()); return; }

        const bool save = res == 3;
        chooser = std::make_unique<FileChooser> (save ? "Save preset" : "Open preset", dir, "*.pulso");
        const int fl = save ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                            : FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles;
        chooser->launchAsync (fl, [this, save] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            if (save) proc.savePreset (f);
            else { proc.loadPreset (f); selectSlot (selectedSlot); }
        });
    });
}

void PulsoEditor::timerCallback()
{
    meter.setLevels (proc.inputPeak.load(), proc.outputPeak.load());

    // header
    const bool live = proc.apvts.getRawParameterValue (pid::mode)->load() < 0.5f;
    liveBtn.setColour (TextButton::textColourOffId, live ? Pal::red : Pal::goldDim);
    const auto ls = proc.getLinkStatus();
    linkBtn.setColour (TextButton::textColourOffId, ls == PulsoProcessor::LinkStatus::active ? Pal::gold
                                                   : ls == PulsoProcessor::LinkStatus::wait ? Pal::ledYellow : Pal::goldDim);
    extraBtn.setColour (TextButton::textColourOffId, proc.apvts.getRawParameterValue (pid::midiOut)->load() > 0.5f
                                                    || proc.apvts.getRawParameterValue (pid::artMode)->load() > 0.5f ? Pal::gold : Pal::goldDim);
    presetPill.setButtonText (proc.getPresetName() + (proc.isDirty() ? " *" : ""));

    // slot column
    auto slotContent = proc.getSlotContent (selectedSlot);
    const bool trim = proc.apvts.getRawParameterValue (pid::trim)->load() > 0.5f;
    trimBtn.setColour (TextButton::textColourOffId, trim ? Pal::red : Pal::redDim);
    artBtn.setButtonText (choices::artMode[(int) proc.apvts.getRawParameterValue (pid::artMode)->load()]);
    int files = 0;
    if (slotContent != nullptr) for (auto& c : slotContent->cells) if (c.sample != nullptr) ++files;
    typeBtn.setButtonText (proc.isLoading (selectedSlot) ? "LOADING" : (slotContent == nullptr ? "EMPTY" : "WAV " + String (files)));
    typeBtn.setColour (TextButton::textColourOffId, slotContent != nullptr && slotContent->numMissing() > 0 ? Pal::ledYellow : Pal::red);

    const bool tagged = slotContent != nullptr && slotContent->tagged;
    const int map = (int) proc.apvts.getRawParameterValue (pid::slot (selectedSlot, "map"))->load();
    vBtn.setColour (TextButton::textColourOffId, tagged ? Pal::redDim.withAlpha (0.5f) : (map == 0 ? Pal::red : Pal::redDim));
    rBtn.setColour (TextButton::textColourOffId, tagged ? Pal::redDim.withAlpha (0.5f) : (map == 1 ? Pal::red : Pal::redDim));
    vBtn.getProperties().set ("outline", (int64) (map == 0 && ! tagged ? Pal::redDim : Colour (0xff2a1512)).getARGB());
    rBtn.getProperties().set ("outline", (int64) (map == 1 && ! tagged ? Pal::redDim : Colour (0xff2a1512)).getARGB());

    for (int s = 0; s < kNumSlots; ++s)
    {
        const int f = proc.slotFlash[(size_t) s].load();
        if (f != lastFlash[(size_t) s]) { lastFlash[(size_t) s] = f; flashGlow[(size_t) s] = 1.0f; }
        flashGlow[(size_t) s] *= 0.78f;

        const bool loaded = proc.getSlotContent (s) != nullptr;
        const bool muted = proc.apvts.getRawParameterValue (pid::slot (s, "mute"))->load() > 0.5f;
        auto* b = slotBtns[s];
        const auto txt = muted ? Pal::red.withAlpha (0.6f) : (loaded ? Colours::white : Colour (0xff6a6a6a));
        b->setColour (TextButton::textColourOffId, txt.interpolatedWith (Pal::gold, flashGlow[(size_t) s]));
        b->getProperties().set ("outline", (int64) (loaded ? Colour (0xff2f4a3a) : Colour (0xff333333))
                                                     .interpolatedWith (Pal::gold, flashGlow[(size_t) s]).getARGB());
        b->repaint();
    }
    for (auto* b : { &vBtn, &rBtn, &trimBtn }) b->repaint();

    // WAVE box: envelope of the last played sample of this slot
    const SampleData* sd = nullptr;
    if (slotContent != nullptr)
    {
        const int lc = proc.lastCell[(size_t) selectedSlot].load();
        if (lc >= 0 && slotContent->cells[(size_t) lc].isPlayable()) sd = slotContent->cells[(size_t) lc].sample.get();
        else for (auto& c : slotContent->cells) if (c.isPlayable()) { sd = c.sample.get(); break; }
    }
    if (sd != waveSample)
    {
        waveSample = sd;
        waveEnvelope.clear();
        if (sd != nullptr)
        {
            const int n = 96, len = sd->audio.getNumSamples();
            const int span = jmin (len - sd->trimStart, (int) (sd->sampleRate * 0.25));
            const float norm = 1.0f / jmax (1.0e-4f, sd->peak);
            for (int i = 0; i < n; ++i)
            {
                const int a = sd->trimStart + span * i / n, b = jmin (len, sd->trimStart + span * (i + 1) / n);
                waveEnvelope.push_back (b > a ? sd->audio.getMagnitude (0, a, b - a) * norm : 0.0f);
            }
        }
    }

    linkBox.repaint();
    waveBox.repaint();
    focusK.repaint();
    content.repaint (0, knobY + 128, 920, 28);   // FOCUS label state
}

void PulsoEditor::paint (Graphics& g)
{
    g.fillAll (Colours::black);
}

void PulsoEditor::paintContent (Graphics& g)
{
    // header
    const auto header = Rectangle<float> (0, 0, (float) baseW, (float) headerH);
    Pal::fillTextured (g, header, Pal::header, Pal::header2, 7);

    // wordmark (our own) + subtitle
    g.setColour (Pal::gold);
    g.setFont (Pal::font (64.0f, true).withExtraKerningFactor (-0.03f));
    g.drawText ("pulso", 44, 4, 220, 70, Justification::centredLeft);
    g.setFont (Pal::font (16.0f));
    g.drawText ("drum re-trigger", 47, 66, 200, 20, Justification::centredLeft);

    // preset pill
    auto pill = presetPill.getBounds().toFloat();
    g.setColour (Colour (0xff2a2722));
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    g.setColour (Pal::goldDim);
    g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() * 0.5f, 1.2f);
    Path tri;
    tri.addTriangle (pill.getRight() - 18, pill.getCentreY() - 2, pill.getRight() - 10, pill.getCentreY() - 2, pill.getRight() - 14, pill.getCentreY() + 2.5f);
    g.setColour (Pal::gold);
    g.fillPath (tri);

    // separators between header buttons
    g.setColour (Pal::goldDim.withAlpha (0.45f));
    for (auto* b : { &liveBtn, &linkBtn, &extraBtn })
        g.drawVerticalLine (b->getRight() + 3, 36.0f, 70.0f);

    // strip
    g.setColour (Colours::black);
    g.fillRect (0, stripY, baseW, stripH);

    // knob row
    Pal::fillTextured (g, Rectangle<float> (0, (float) knobY, (float) baseW, (float) (baseH - knobY)), Pal::knobRow, Colour (0xff211f1a), 11);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawHorizontalLine (knobY, 0.0f, (float) baseW);

    const bool focusActive = proc.apvts.getRawParameterValue (pid::focusOn)->load() > 0.5f
                          && proc.apvts.getRawParameterValue (pid::mode)->load() > 0.5f;
    for (auto& k : knobs)
    {
        const bool dimmed = k.slider == &focusK && ! focusActive;
        g.setColour (dimmed ? Pal::dim : Pal::gold);
        g.setFont (Pal::font (16.0f));
        g.drawText (k.name, k.area.getX(), knobY + 130, k.area.getWidth(), 22, Justification::centred);
    }
}

void PulsoEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setTransform (AffineTransform::scale (scale));
    content.setBounds (0, 0, baseW, baseH);

    // header
    presetPill.setBounds (394, 40, 216, 22);
    const int bx[] = { 660, 742, 822, 902 };
    const int bw[] = { 76, 74, 74, 92 };
    TextButton* hb[] = { &liveBtn, &linkBtn, &extraBtn, &samplesBtn };
    for (int i = 0; i < 4; ++i) hb[i]->setBounds (bx[i], 38, bw[i], 30);

    // strip
    matrix.setBounds (8, stripY + 3, 292, 90);
    const int cx = 308, cw = 80, rowH = 15, step = 17, y0 = stripY + 7;
    trimBtn.setBounds (cx, y0, cw, rowH);
    artBtn.setBounds  (cx, y0 + step, cw, rowH);
    typeBtn.setBounds (cx, y0 + 2 * step, cw, rowH);
    vBtn.setBounds    (cx, y0 + 3 * step, cw / 2 - 1, rowH);
    rBtn.setBounds    (cx + cw / 2 + 1, y0 + 3 * step, cw / 2 - 1, rowH);
    for (int i = 0; i < slotBtns.size(); ++i)
        slotBtns[i]->setBounds (cx + i * (cw / 4), y0 + 4 * step, cw / 4 - 2, rowH + 2);
    slotPanel.setBounds (396, stripY, 134, stripH);

    const int px = 538, pw = (baseW - 8 - px - 18) / 4, ph = 38;
    ParamBox* boxes[] = { &rrModeBox, &rrResetBox, &phaseBox, &linkBox, &hpfBox, &lpfBox, &waveBox, &nameBox };
    for (int i = 0; i < 8; ++i)
        boxes[i]->setBounds (px + (i % 4) * (pw + 6), stripY + 7 + (i / 4) * (ph + 4), pw, ph);
    if (nameEditor != nullptr) nameEditor->setBounds (nameBox.getBounds().reduced (6, 14).translated (0, 6));

    // scope
    scope.setBounds (0, scopeY, baseW, knobY - scopeY);

    // knobs
    const int kcx[] = { 100, 227, 353, 479, 605, 731, 857 };
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i].area = Rectangle<int> (kcx[i] - 60, knobY, 120, 160);
        knobs[i].slider->setBounds (Rectangle<int> (92, 92).withCentre ({ kcx[i], knobY + 70 }));
    }
    meter.setBounds (930, knobY + 8, 40, 148);
    helpBtn.setBounds (12, baseH - 32, 22, 22);
}
