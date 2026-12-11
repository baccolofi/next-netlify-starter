#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

// Rolling waveform of the incoming signal (on the output timeline) with
// accepted-hit markers coloured by their FOCUS colour, rejected-hit markers,
// HOLD shading and the detection threshold.
class ScopeView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit ScopeView (PulsoProcessor&);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onMidiIconClicked;

private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<float> zoomBox() const;
    juce::Rectangle<float> midiBox() const;

    PulsoProcessor& proc;
    int zoom = 1;
    int lastMidiFlash = 0;
    float midiGlow = 0.0f;
};
