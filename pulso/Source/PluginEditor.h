#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/ScopeView.h"
#include "ui/MatrixView.h"
#include "ui/SlotPanel.h"

// Steel-blue parameter box: small label on top, bold value below.
// Choice = popup menu, bool = toggle, frequency = drag bar; or fully custom.
class ParamBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamBox (PulsoProcessor&, const juce::String& title);
    void setParameter (const juce::String& paramId);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    std::function<void()> onClick;                                       // replaces the default action
    std::function<juce::String()> valueText;                             // custom value text
    std::function<void (juce::Graphics&, juce::Rectangle<float>)> customPaint;

private:
    bool isFrequency() const;
    PulsoProcessor& proc;
    juce::String title;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    float value = 0.0f, dragStart = 0.0f;
};

// FOCUS knob: pointer = centre of the colour range, wheel = width, click = on/off.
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

// Segmented LED meters "I" / "O".
class LedMeter : public juce::Component
{
public:
    void setLevels (float in, float out);
    void paint (juce::Graphics&) override;
private:
    float levels[2] {}, holds[2] {};
};

// Slot button: click selects, double-click mutes.
class SlotButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<void()> onDoubleClick;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
};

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

    static constexpr int baseW = 1008, baseH = 590;

private:
    void timerCallback() override;
    void paintContent (juce::Graphics&);
    void selectSlot (int s);
    void showSamplesMenu (juce::Component& target);
    void showLinkMenu (juce::Component& target);
    void showExtraMenu();
    void showPresetMenu();
    void showArtMenu();
    void showCallOut (std::unique_ptr<juce::Component>, juce::Component& target);
    void editName();
    void setParamValue (const juce::String& id, float value);

    struct Knob
    {
        juce::Slider* slider = nullptr;
        juce::String name;
        juce::Rectangle<int> area;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    PulsoProcessor& proc;
    PulsoLook look;
    juce::TooltipWindow tooltips { this, 700 };
    bool helpOn = false;

    Canvas content;

    // header
    juce::TextButton presetPill, liveBtn { "LIVE" }, linkBtn { "LINK" }, extraBtn { "EXTRA" }, samplesBtn { "SAMPLES" };

    // strip
    MatrixView matrix;
    juce::TextButton trimBtn { "TRIM" }, artBtn { "ART OFF" }, typeBtn { "WAV" }, vBtn { "V" }, rBtn { "R" };
    juce::OwnedArray<SlotButton> slotBtns;
    SlotPanel slotPanel;
    ParamBox rrModeBox, rrResetBox, phaseBox, linkBox, hpfBox, lpfBox, waveBox, nameBox;
    std::unique_ptr<juce::TextEditor> nameEditor;
    int selectedSlot = 0;
    std::array<int, kNumSlots> lastFlash {};
    std::array<float, kNumSlots> flashGlow {};

    // scope
    ScopeView scope;

    // knob row
    juce::Slider inputK, thresholdK, holdK, levelingK, mixK, outputK;
    FocusKnob focusK;
    std::vector<Knob> knobs;
    LedMeter meter;
    juce::TextButton helpBtn { "?" };

    std::unique_ptr<juce::FileChooser> chooser;

    // WAVE box cache
    const SampleData* waveSample = nullptr;
    std::vector<float> waveEnvelope;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PulsoEditor)
};
