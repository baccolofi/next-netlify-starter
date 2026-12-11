#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/ScopeView.h"
#include "ui/MatrixView.h"
#include "ui/SlotPanel.h"

// Compact parameter box: title + value. Choice = popup menu, bool = toggle,
// float = horizontal drag bar (double-click resets).
class ParamChip : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamChip (PulsoProcessor&, const juce::String& title);
    void setParameter (const juce::String& paramId);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    std::function<void()> onClickOverride;   // e.g. ART opens a panel

private:
    PulsoProcessor& proc;
    juce::String title;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    float value = 0.0f, dragStart = 0.0f;
};

// FOCUS: knob position = centre of the colour range, wheel = width,
// click without dragging = on/off.
class FocusKnob : public juce::Slider
{
public:
    explicit FocusKnob (PulsoProcessor&);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    PulsoProcessor& proc;
};

class LevelMeter : public juce::Component
{
public:
    void setLevels (float in, float out);
    void paint (juce::Graphics&) override;
private:
    float levels[2] {}, holds[2] {};
};

// Plain component whose painting is delegated (lets the scaled content draw its own background).
struct Canvas : public juce::Component
{
    std::function<void (juce::Graphics&)> painter;
    void paint (juce::Graphics& g) override { if (painter) painter (g); }
};

class PulsoEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PulsoEditor (PulsoProcessor&);
    ~PulsoEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 1040, baseH = 650;

private:
    void timerCallback() override;
    void selectSlot (int s);
    void showSamplesMenu();
    void showLinkMenu();
    void showCallOut (std::unique_ptr<juce::Component>, juce::Component& target);
    void setScale (float s);
    void paintContent (juce::Graphics&);

    struct Knob
    {
        juce::Slider* slider = nullptr;
        juce::String name;
        juce::Rectangle<int> area;
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    PulsoProcessor& proc;
    PulsoLook look;
    juce::TooltipWindow tooltips { this, 600 };

    Canvas content;                       // everything lives here; scaled as a whole
    float scale = 1.0f;

    // header
    juce::TextEditor nameEditor;
    juce::TextButton liveBtn { "LIVE" }, studioBtn { "STUDIO" }, linkBtn { "LINK" }, artBtn { "ART" },
                     midiBtn { "MIDI OUT" }, samplesBtn { "SAMPLES" };
    std::unique_ptr<juce::ParameterAttachment> modeAtt;
    juce::ComboBox scaleBox;

    // strip
    MatrixView matrix;
    juce::OwnedArray<juce::TextButton> slotBtns;
    SlotPanel slotPanel;
    ParamChip rrModeChip, rrResetChip, mapChip, trimChip, hpfChip, lpfChip, phaseChip, artChip;
    int selectedSlot = 0;
    std::array<int, kNumSlots> lastFlash {};
    std::array<float, kNumSlots> flashGlow {};

    // scope
    ScopeView scope;

    // knob row
    juce::Slider inputK, thresholdK, holdK, levelingK, mixK, outputK;
    FocusKnob focusK;
    std::vector<Knob> knobs;
    LevelMeter meter;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> focusAtt;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PulsoEditor)
};
