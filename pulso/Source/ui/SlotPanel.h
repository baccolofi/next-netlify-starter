#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

// Per-slot velocity response. Drag = move the bend, wheel = sharpness, double-click = reset.
class VelCurveView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit VelCurveView (PulsoProcessor&);
    void setSlot (int s) { slot = s; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override { repaint(); }
    juce::RangedAudioParameter* param (const char* name) const;
    PulsoProcessor& proc;
    int slot = 0;
    float dragStartMid = 0.5f;
};

// Gain / pan / pitch / mute / solo of the selected slot.
class SlotMixer : public juce::Component
{
public:
    explicit SlotMixer (PulsoProcessor&);
    void setSlot (int s);
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

private:
    PulsoProcessor& proc;
    int slot = 0;
    juce::Slider gain { juce::Slider::LinearBar, juce::Slider::NoTextBox };
    juce::Slider pan  { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider pitch{ juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::TextButton mute { "M" }, solo { "S" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainA, panA, pitchA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteA, soloA;
};

// Red framed panel that flips between VEL CURVE and the slot mixer with the ^ / v chevrons.
class SlotPanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SlotPanel (PulsoProcessor&);
    void setSlot (int s);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> frame() const;
    void flip();
    PulsoProcessor& proc;
    int slot = 0;
    bool showMixer = false;
    VelCurveView curve;
    SlotMixer mixer;
};
