#include "Params.h"

using namespace juce;

namespace
{
    using APF = AudioParameterFloat;
    using APB = AudioParameterBool;
    using APC = AudioParameterChoice;
    using API = AudioParameterInt;

    AudioParameterFloatAttributes withLabel (const String& label, int decimals = 1)
    {
        return AudioParameterFloatAttributes()
            .withLabel (label)
            .withStringFromValueFunction ([decimals] (float v, int) { return String (v, decimals); });
    }

    NormalisableRange<float> freqRange (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    const int v = 1;

    layout.add (std::make_unique<APF> (ParameterID { pid::input, v },     "Input",     NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, withLabel ("dB")));
    layout.add (std::make_unique<APF> (ParameterID { pid::threshold, v }, "Threshold", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, withLabel ("")));
    layout.add (std::make_unique<APF> (ParameterID { pid::hold, v },      "Hold",      [] { NormalisableRange<float> r (8.0f, 250.0f, 0.1f); r.setSkewForCentre (40.0f); return r; }(), 15.0f, withLabel ("ms")));
    layout.add (std::make_unique<APF> (ParameterID { pid::hpf, v },       "Det HPF",   freqRange (24.0f, 2000.0f, 200.0f), 24.0f, withLabel ("Hz", 0)));
    layout.add (std::make_unique<APF> (ParameterID { pid::lpf, v },       "Det LPF",   freqRange (1000.0f, 20000.0f, 6000.0f), 20000.0f, withLabel ("Hz", 0)));
    layout.add (std::make_unique<APB> (ParameterID { pid::focusOn, v },   "Focus On",  false));
    layout.add (std::make_unique<APF> (ParameterID { pid::focusPos, v },  "Focus Position", NormalisableRange<float> (0.0f, 1.0f), 0.5f, withLabel ("", 2)));
    layout.add (std::make_unique<APF> (ParameterID { pid::focusWidth, v },"Focus Width",    NormalisableRange<float> (0.05f, 1.0f), 0.4f, withLabel ("", 2)));
    layout.add (std::make_unique<APF> (ParameterID { pid::leveling, v },  "Leveling",  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, withLabel ("%", 0)));
    layout.add (std::make_unique<APF> (ParameterID { pid::mix, v },       "Mix",       NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, withLabel ("%", 0)));
    layout.add (std::make_unique<APB> (ParameterID { pid::phase, v },     "Phase",     false));
    layout.add (std::make_unique<APF> (ParameterID { pid::output, v },    "Output",    NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, withLabel ("dB")));
    layout.add (std::make_unique<APC> (ParameterID { pid::mode, v },      "Mode",      choices::mode, 1));
    layout.add (std::make_unique<APB> (ParameterID { pid::linkOn, v },    "Link On",   true));

    layout.add (std::make_unique<APC> (ParameterID { pid::rrMode, v },    "RR Mode",   choices::rrMode, 0));
    layout.add (std::make_unique<APC> (ParameterID { pid::rrReset, v },   "RR Reset",  choices::rrReset, 1));
    layout.add (std::make_unique<APB> (ParameterID { pid::trim, v },      "Trim",      true));
    layout.add (std::make_unique<APB> (ParameterID { pid::playback, v },  "Sample Playback", true));

    layout.add (std::make_unique<APC> (ParameterID { pid::artMode, v },   "Articulation Mode", choices::artMode, 0));
    layout.add (std::make_unique<API> (ParameterID { pid::artSlot, v },   "Articulation Slot", 1, kNumSlots, 1));
    layout.add (std::make_unique<APF> (ParameterID { pid::artSplit1, v }, "Art Split 1", NormalisableRange<float> (0.0f, 1.0f), 0.25f));
    layout.add (std::make_unique<APF> (ParameterID { pid::artSplit2, v }, "Art Split 2", NormalisableRange<float> (0.0f, 1.0f), 0.50f));
    layout.add (std::make_unique<APF> (ParameterID { pid::artSplit3, v }, "Art Split 3", NormalisableRange<float> (0.0f, 1.0f), 0.75f));
    layout.add (std::make_unique<APB> (ParameterID { pid::artFull, v },   "Art Zone Full Range", false));

    layout.add (std::make_unique<APB> (ParameterID { pid::midiOut, v },   "MIDI Out",  false));
    layout.add (std::make_unique<APC> (ParameterID { pid::midiMode, v },  "MIDI Mode", choices::midiMode, 0));
    layout.add (std::make_unique<API> (ParameterID { pid::midiNote, v },  "MIDI Note", 0, 127, 38));
    layout.add (std::make_unique<API> (ParameterID { pid::midiChan, v },  "MIDI Channel", 1, 16, 10));
    layout.add (std::make_unique<APF> (ParameterID { pid::midiLen, v },   "MIDI Note Length", NormalisableRange<float> (1.0f, 200.0f, 1.0f), 30.0f, withLabel ("ms", 0)));
    layout.add (std::make_unique<APC> (ParameterID { pid::midiVelSrc, v },"MIDI Velocity Source", choices::velSrc, 0));

    const int defaultNotes[kNumSlots] = { 38, 40, 37, 39 };

    for (int s = 0; s < kNumSlots; ++s)
    {
        const String n = "Slot " + String (s + 1) + " ";
        layout.add (std::make_unique<APF> (ParameterID { pid::slot (s, "gain"), v },  n + "Gain",  NormalisableRange<float> (-48.0f, 12.0f, 0.1f), 0.0f, withLabel ("dB")));
        layout.add (std::make_unique<APF> (ParameterID { pid::slot (s, "pan"), v },   n + "Pan",   NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f, withLabel ("", 2)));
        layout.add (std::make_unique<APF> (ParameterID { pid::slot (s, "pitch"), v }, n + "Pitch", NormalisableRange<float> (-6.0f, 6.0f, 0.01f), 0.0f, withLabel ("st", 2)));
        layout.add (std::make_unique<APB> (ParameterID { pid::slot (s, "mute"), v },  n + "Mute",  false));
        layout.add (std::make_unique<APB> (ParameterID { pid::slot (s, "solo"), v },  n + "Solo",  false));
        layout.add (std::make_unique<APF> (ParameterID { pid::slot (s, "velMid"), v },   n + "Curve Bend",  NormalisableRange<float> (0.05f, 0.95f), 0.5f, withLabel ("", 2)));
        layout.add (std::make_unique<APF> (ParameterID { pid::slot (s, "velSharp"), v }, n + "Curve Sharpness", [] { NormalisableRange<float> r (0.5f, 20.0f); r.setSkewForCentre (4.0f); return r; }(), 1.0f, withLabel ("", 2)));
        layout.add (std::make_unique<API> (ParameterID { pid::slot (s, "rangeLo"), v }, n + "Layer Low",  1, kMaxVel, 1));
        layout.add (std::make_unique<API> (ParameterID { pid::slot (s, "rangeHi"), v }, n + "Layer High", 1, kMaxVel, kMaxVel));
        layout.add (std::make_unique<APC> (ParameterID { pid::slot (s, "map"), v },     n + "Auto Map",   choices::map, 0));
        layout.add (std::make_unique<API> (ParameterID { pid::slot (s, "note"), v },    n + "MIDI Note",  0, 127, defaultNotes[s]));
    }

    return layout;
}
