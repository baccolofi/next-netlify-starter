#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

// 12 velocity columns x 12 round-robin rows of the selected slot.
//  - range bar (top): drag the low/high layer handles
//  - column strip: click / drag to include or exclude velocity columns
//  - cells: click = audition, drag = move/swap (Cmd/Ctrl = copy),
//           double-click = disable/enable, Alt-click = clear slot
//  - drop audio files or folders to load them into the slot
class MatrixView : public juce::Component,
                   public juce::FileDragAndDropTarget,
                   public juce::TooltipClient,
                   private juce::Timer
{
public:
    explicit MatrixView (PulsoProcessor&);

    void setSlot (int s) { slot = s; repaint(); }
    int getSlot() const  { return slot; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }

    juce::String getTooltip() override;

private:
    void timerCallback() override;
    juce::Rectangle<float> gridArea() const;
    juce::Rectangle<float> rangeBar() const;
    juce::Rectangle<float> maskBar() const;
    juce::Rectangle<float> expandHandle() const;
    int cellAt (juce::Point<float>) const;          // -1 if none
    int columnAt (float x) const;
    void getDims (int& cols, int& rows) const;      // displayed size (adapts to the loaded layout)
    void setIntParam (const juce::String& id, int value);

    PulsoProcessor& proc;
    int slot = 0;
    int hoverCell = -1, dragFrom = -1, dragTarget = -1;
    int draggingRange = 0;                           // 0 none, 1 lo, 2 hi
    int paintMaskValue = -1;                         // when painting the column strip
    bool dragHover = false, dragged = false, expanded = false;
    int lastFlash = 0, flashCell = -1;
    float flash = 0.0f;
};
