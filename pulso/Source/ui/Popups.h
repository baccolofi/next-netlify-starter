#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

// Small labelled grid of attached controls used inside CallOutBoxes.
class ParamForm : public juce::Component
{
public:
    explicit ParamForm (PulsoProcessor& p) : proc (p) {}
    void resized() override;
    void paint (juce::Graphics&) override;

protected:
    void addToggle (const juce::String& label, const juce::String& paramId);
    void addChoice (const juce::String& label, const juce::String& paramId);
    void addSlider (const juce::String& label, const juce::String& paramId);
    void addButton (const juce::String& label, std::function<void()> fn);
    void addHeading (const juce::String& text);

    PulsoProcessor& proc;

private:
    struct Row
    {
        juce::String label;
        std::unique_ptr<juce::Component> comp;
        bool heading = false;
    };
    std::vector<Row> rows;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> bAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> cAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sAtt;
};

class MidiPanel : public ParamForm
{
public:
    explicit MidiPanel (PulsoProcessor&);
};

class ArticulationPanel : public ParamForm
{
public:
    explicit ArticulationPanel (PulsoProcessor&);
};
