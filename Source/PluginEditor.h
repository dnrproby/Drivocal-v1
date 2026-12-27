#pragma once
#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/WaveformView.h"

struct IconButton : public juce::Button
{
    enum Icon { Brush, Eraser, Hand, Scissors, Gear, Power };
    explicit IconButton (Icon i) : juce::Button ({}), icon (i) {}
    void paintButton (juce::Graphics&, bool, bool) override;
    Icon icon;
};

struct DragButton : public juce::TextButton
{
    using juce::TextButton::TextButton;
    std::function<void()> onDragOut;
    bool started = false;
    void mouseDown (const juce::MouseEvent& e) override { started = false; juce::TextButton::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! started && e.getDistanceFromDragStart() > 6 && onDragOut) { started = true; onDragOut(); }
    }
};

// Lienzo fijo de 920x620 que se escala con la ventana
class DrivocalView : public juce::Component, private juce::Timer
{
public:
    explicit DrivocalView (DrivocalProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showSettings();

    DrivocalProcessor& proc;
    WaveformView wave;
    juce::ComboBox presets;
    DragButton toDaw { "TO DAW" };
    juce::TextButton capture { "CAPTURE" }, play { "PLAY" };
    IconButton gear { IconButton::Gear }, power { IconButton::Power };
    IconButton tools[4] { IconButton { IconButton::Brush }, IconButton { IconButton::Eraser },
                          IconButton { IconButton::Hand }, IconButton { IconButton::Scissors } };
    juce::TextButton fx[drv::NumEffects];
    juce::Slider knobs[6];
    juce::Label values[6];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[6];
    std::unique_ptr<juce::FileChooser> chooser;
    float inMeter = 0, outMeter = 0;
};

class DrivocalEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer
{
public:
    explicit DrivocalEditor (DrivocalProcessor&);
    ~DrivocalEditor() override;
    void resized() override;

private:
    ui::LookAndFeel lnf;
    DrivocalView view;
};
