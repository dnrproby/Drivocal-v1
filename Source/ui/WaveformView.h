#pragma once
#include "../PluginProcessor.h"
#include "LookAndFeel.h"

class WaveformView : public juce::Component, public juce::FileDragAndDropTarget, private juce::ScrollBar::Listener
{
public:
    enum Tool { Brush = 0, Eraser, Select, Split };
    explicit WaveformView (DrivocalProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void setTool (Tool t) { tool = t; selected = -1; repaint(); }

private:
    void scrollBarMoved (juce::ScrollBar*, double) override;
    juce::Rectangle<float> plot() const;
    float beatToX (double) const;
    double xToBeat (float, bool snapped) const;
    void updateScroll();

    DrivocalProcessor& proc;
    juce::ScrollBar scroll { false };
    juce::TextEditor markerEditor;
    Tool tool = Brush;
    double viewStart = 0.0, viewSize = 1.0; // fracción visible del clip
    double dragStart = 0, dragEnd = 0, markerBeat = 0;
    bool dragging = false;
    int selected = -1;
    BeatRegion original {};
};
