#include "Popups.h"
#include "LookAndFeel.h"

using namespace juce;

namespace { constexpr int rowH = 26, labelW = 150, controlW = 170; }

void ParamForm::addHeading (const String& text)
{
    rows.push_back ({ text, nullptr, true });
}

void ParamForm::addToggle (const String& label, const String& id)
{
    auto b = std::make_unique<TextButton> (label);
    b->setClickingTogglesState (true);
    b->getProperties().set ("outline", (int64) Pal::goldDim.getARGB());
    b->getProperties().set ("fillOn", (int64) Pal::gold.getARGB());
    b->setColour (TextButton::textColourOnId, Colours::black);
    b->setColour (TextButton::textColourOffId, Pal::goldDim);
    bAtt.push_back (std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b));
    addAndMakeVisible (*b);
    rows.push_back ({ {}, std::move (b), false });
}

void ParamForm::addChoice (const String& label, const String& id)
{
    auto c = std::make_unique<ComboBox>();
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c->addItemList (p->choices, 1);
    cAtt.push_back (std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, *c));
    addAndMakeVisible (*c);
    rows.push_back ({ label, std::move (c), false });
}

void ParamForm::addSlider (const String& label, const String& id)
{
    auto s = std::make_unique<Slider> (Slider::LinearBar, Slider::TextBoxLeft);
    s->getProperties().set ("barColour", (int64) Pal::goldDim.getARGB());
    sAtt.push_back (std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *s));
    addAndMakeVisible (*s);
    rows.push_back ({ label, std::move (s), false });
}

void ParamForm::addButton (const String& label, std::function<void()> fn)
{
    auto b = std::make_unique<TextButton> (label);
    b->getProperties().set ("outline", (int64) Pal::goldDim.getARGB());
    b->setColour (TextButton::textColourOffId, Pal::gold);
    b->onClick = std::move (fn);
    addAndMakeVisible (*b);
    rows.push_back ({ {}, std::move (b), false });
}

void ParamForm::resized()
{
    int y = 8;
    for (auto& r : rows)
    {
        if (r.comp != nullptr)
        {
            if (r.label.isEmpty()) r.comp->setBounds (labelW + 8, y + 2, controlW, rowH - 4);
            else                   r.comp->setBounds (labelW + 8, y + 2, controlW, rowH - 4);
        }
        y += rowH;
    }
    setSize (labelW + controlW + 16, y + 8);
}

void ParamForm::paint (Graphics& g)
{
    g.fillAll (Colour (0xff1c1a16));
    int y = 8;
    for (auto& r : rows)
    {
        if (r.heading)
        {
            g.setColour (Pal::gold);
            g.setFont (Pal::font (12.0f, true));
            g.drawText (r.label, 8, y, getWidth() - 16, rowH, Justification::centredLeft);
            g.setColour (Pal::goldDim.withAlpha (0.4f));
            g.drawHorizontalLine (y + rowH - 3, 8.0f, (float) getWidth() - 8.0f);
        }
        else if (r.label.isNotEmpty())
        {
            g.setColour (Pal::goldDim);
            g.setFont (Pal::font (12.0f));
            g.drawText (r.label, 8, y, labelW, rowH, Justification::centredLeft);
        }
        y += rowH;
    }
}

//==============================================================================
MidiPanel::MidiPanel (PulsoProcessor& p) : ParamForm (p)
{
    addHeading ("MIDI OUT");
    addToggle ("MIDI OUT", pid::midiOut);
    addChoice ("Mode", pid::midiMode);
    addSlider ("Single note", pid::midiNote);
    addSlider ("Channel", pid::midiChan);
    addSlider ("Note length (ms)", pid::midiLen);
    addChoice ("Velocity source", pid::midiVelSrc);
    addHeading ("SLOT NOTES (BY SLOT)");
    for (int s = 0; s < kNumSlots; ++s)
        addSlider ("Slot " + String (s + 1) + " note", pid::slot (s, "note"));
    addHeading ("UTILITIES");
    addToggle ("SAMPLE PLAYBACK", pid::playback);
    addButton ("TEST NOTE", [this] { proc.requestTestNote(); });
    addButton ("PANIC", [this] { proc.requestPanic(); });
    resized();
}

ArticulationPanel::ArticulationPanel (PulsoProcessor& p) : ParamForm (p)
{
    addHeading ("ARTICULATION");
    addChoice ("Mode", pid::artMode);
    addSlider ("DAW slot (ART DAW)", pid::artSlot);
    addHeading ("VELOCITY ZONES (ART VEL)");
    addSlider ("Slot 1 | 2 split", pid::artSplit1);
    addSlider ("Slot 2 | 3 split", pid::artSplit2);
    addSlider ("Slot 3 | 4 split", pid::artSplit3);
    addToggle ("MAP EACH ZONE TO FULL RANGE", pid::artFull);
    resized();
}
