#include "PluginEditor.h"

static const char* knobIds[]   = { "mix", "rate", "feedback", "curve", "tone", "output" };
static const char* knobNames[] = { "MIX", "TIME / RATE", "FEEDBACK", "CURVE", "TONE", "OUTPUT" };
static const juce::uint32 knobColours[] = { 0xff00e5ff, 0xff4da3ff, 0xffff2a85, 0xff39ff14, 0xffff9100, 0xff00e5ff };

void IconButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const bool on = getToggleState();
    const auto r = getLocalBounds().toFloat().reduced (1);
    g.setColour (on ? ui::cyan.withAlpha (0.2f) : ui::panel.brighter (over ? 0.15f : 0.0f));
    g.fillRoundedRectangle (r, 5);
    g.setColour (on ? ui::cyan : ui::border);
    g.drawRoundedRectangle (r, 5, 1.0f);

    juce::Path p; // dibujado en una caja de 20x20
    if (icon == Brush)       { p.startNewSubPath (3, 17); p.lineTo (5, 12); p.lineTo (14, 3); p.lineTo (17, 6); p.lineTo (8, 15); p.closeSubPath(); }
    else if (icon == Eraser) { p.startNewSubPath (2, 13); p.lineTo (10, 4); p.lineTo (18, 10); p.lineTo (12, 17); p.lineTo (6, 17); p.closeSubPath(); p.startNewSubPath (6, 9); p.lineTo (14, 15); }
    else if (icon == Hand)   { p.startNewSubPath (5, 2); p.lineTo (5, 16); p.lineTo (9, 12); p.lineTo (12, 18); p.lineTo (14, 17); p.lineTo (11, 11); p.lineTo (16, 11); p.closeSubPath(); }
    else if (icon == Scissors) { p.addEllipse (2, 2, 5, 5); p.addEllipse (2, 13, 5, 5); p.startNewSubPath (6, 6); p.lineTo (18, 15); p.startNewSubPath (6, 14); p.lineTo (18, 5); }
    else if (icon == Gear)
    {
        p.addStar ({ 10, 10 }, 8, 6.0f, 9.0f);
        p.addEllipse (7, 7, 6, 6);
    }
    else { p.addCentredArc (10, 11, 7, 7, 0, 0.7f, 5.58f, true); p.startNewSubPath (10, 2); p.lineTo (10, 10); }

    g.setColour (on ? ui::cyan : ui::text);
    g.strokePath (p, juce::PathStrokeType (1.6f),
                  juce::AffineTransform::translation (r.getCentreX() - 10, r.getCentreY() - 10));
}

DrivocalView::DrivocalView (DrivocalProcessor& p) : proc (p), wave (p)
{
    addAndMakeVisible (wave);
    presets.addItemList ({ "Default Vocal FX", "Reggaeton Throw", "Dark Demon", "Telephone Vox" }, 1);
    presets.setSelectedItemIndex (proc.presetIndex.load(), juce::dontSendNotification);
    presets.setJustificationType (juce::Justification::centred);
    presets.onChange = [this] { proc.loadPreset (presets.getSelectedItemIndex()); };

    for (juce::Component* c : { (juce::Component*) &presets, (juce::Component*) &toDaw, (juce::Component*) &capture,
                                (juce::Component*) &play, (juce::Component*) &gear, (juce::Component*) &power })
        addAndMakeVisible (c);

    toDaw.onDragOut = [this]
    {
        const auto file = proc.exportWav();
        if (file.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, &toDaw);
    };

    capture.setColour (juce::TextButton::textColourOnId, juce::Colour (0xffff4d4d));
    capture.onClick = [this]
    {
        if (proc.captureState.load() == DrivocalProcessor::Idle) proc.arm();
        else proc.cancelCapture();
    };
    play.setColour (juce::TextButton::textColourOnId, ui::cyan);
    play.onClick = [this] { proc.preview = ! proc.preview.load(); };
    gear.onClick = [this] { showSettings(); };

    power.setClickingTogglesState (false);
    power.onClick = [this]
    {
        if (auto* bypass = proc.apvts.getParameter ("bypass"))
            bypass->setValueNotifyingHost (bypass->getValue() > 0.5f ? 0.0f : 1.0f);
    };

    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible (tools[i]);
        tools[i].setClickingTogglesState (true);
        tools[i].setRadioGroupId (1);
        tools[i].onClick = [this, i] { wave.setTool ((WaveformView::Tool) i); };
    }
    tools[0].setToggleState (true, juce::dontSendNotification);

    for (int i = 0; i < drv::NumEffects; ++i)
    {
        addAndMakeVisible (fx[i]);
        fx[i].setButtonText (ui::fxName (i));
        fx[i].setColour (juce::TextButton::textColourOnId, ui::fxColour (i));
        fx[i].getProperties().set ("led", true);
        fx[i].onClick = [this, i]
        {
            proc.brush = i;
            tools[0].setToggleState (true, juce::sendNotificationSync);
        };
    }

    for (int i = 0; i < 6; ++i)
    {
        addAndMakeVisible (knobs[i]);
        addAndMakeVisible (values[i]);
        knobs[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knobs[i].setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        knobs[i].setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (knobColours[i]));
        values[i].setJustificationType (juce::Justification::centred);
        values[i].setColour (juce::Label::textColourId, juce::Colour (knobColours[i]));
        attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, knobIds[i], knobs[i]);
    }
    startTimerHz (30);
}

void DrivocalView::resized()
{
    presets.setBounds (320, 15, 280, 34);
    capture.setBounds (612, 17, 82, 30);
    toDaw.setBounds (702, 17, 82, 30);
    gear.setBounds (792, 17, 30, 30);
    power.setBounds (830, 17, 30, 30);
    for (int i = 0; i < 4; ++i) tools[i].setBounds (30 + i * 36, 86, 34, 32);
    play.setBounds (826, 88, 64, 28);
    wave.setBounds (22, 124, 876, 270);
    for (int i = 0; i < drv::NumEffects; ++i) fx[i].setBounds (20 + i * 127, 418, 118, 32);
    for (int i = 0; i < 6; ++i)
    {
        knobs[i].setBounds (30 + i * 126, 495, 90, 80);
        values[i].setBounds (30 + i * 126, 576, 90, 20);
    }
}

void DrivocalView::paint (juce::Graphics& g)
{
    g.fillAll (ui::bg);
    for (int y = 0; y < getHeight(); y += 2) // textura de metal cepillado
    {
        g.setColour (juce::Colours::white.withAlpha ((y * 37 % 11) * 0.0018f));
        g.drawHorizontalLine (y, 0, (float) getWidth());
    }
    g.setColour (ui::panel.withAlpha (0.9f));
    const juce::Rectangle<int> panels[] { { 8, 8, 904, 50 }, { 14, 74, 892, 332 }, { 8, 460, 904, 152 } };
    for (auto r : panels)
    {
        g.fillRoundedRectangle (r.toFloat(), 9);
        g.setColour (ui::border);
        g.drawRoundedRectangle (r.toFloat(), 9, 1);
        g.setColour (ui::panel.withAlpha (0.9f));
    }

    juce::Path logo;
    const float h[] = { 4, 12, 24, 16, 30, 10, 5 };
    for (int i = 0; i < 7; ++i) { logo.startNewSubPath (24.0f + i * 4, 33 - h[i] / 2); logo.lineTo (24.0f + i * 4, 33 + h[i] / 2); }
    g.setColour (ui::cyan);
    g.strokePath (logo, juce::PathStrokeType (2.0f));
    g.setFont (ui::font (27.0f, true));
    g.drawText ("Drivocal", 58, 16, 120, 34, juce::Justification::left);
    g.setColour (ui::dim);
    g.setFont (ui::font (16.0f));
    g.drawText ("v1", 176, 21, 24, 28, juce::Justification::left);
    g.setColour (ui::border);
    g.fillRoundedRectangle (204, 24, 42, 19, 3);
    g.setColour (ui::text);
    g.setFont (ui::font (11.0f, true));
    g.drawText ("VST3", 204, 24, 42, 19, juce::Justification::centred);
    g.setColour (ui::dim);
    g.drawText (juce::String (proc.hostBpm.load(), 1) + " BPM", 190, 92, 90, 20, juce::Justification::left);

    g.setFont (ui::font (12.0f, true));
    g.setColour (ui::text);
    for (int i = 0; i < 6; ++i) g.drawText (knobNames[i], 20 + i * 126, 472, 110, 18, juce::Justification::centred);

    auto meter = [&g] (int x, int y, int height, float level)
    {
        const float db = juce::Decibels::gainToDecibels (level, -48.0f);
        const int segments = height / 4, lit = juce::roundToInt ((db + 48.0f) / 48.0f * segments);
        for (int s = 0; s < segments; ++s)
        {
            const auto c = s > segments * 9 / 10 ? juce::Colours::red : s > segments * 7 / 10 ? juce::Colours::yellow : juce::Colours::limegreen;
            g.setColour (s < lit ? c : ui::border.withAlpha (0.5f));
            g.fillRect (x, y + height - (s + 1) * 4, 9, 3);
        }
    };
    meter (874, 18, 28, outMeter);
    meter (822, 476, 100, inMeter);
    meter (858, 476, 100, outMeter);
    g.setColour (ui::dim);
    g.drawText ("IN", 812, 580, 28, 14, juce::Justification::centred);
    g.drawText ("OUT", 848, 580, 30, 14, juce::Justification::centred);
    g.drawText ("DRY / WET", 796, 594, 100, 14, juce::Justification::centred);
}

void DrivocalView::timerCallback()
{
    inMeter = juce::jmax (proc.inLevel.load(), inMeter * 0.85f);
    outMeter = juce::jmax (proc.outLevel.load(), outMeter * 0.85f);
    for (int i = 0; i < 6; ++i)
        if (auto* p = proc.apvts.getParameter (knobIds[i]))
            values[i].setText (p->getCurrentValueAsText().toUpperCase(), juce::dontSendNotification);
    for (int i = 0; i < drv::NumEffects; ++i) fx[i].setToggleState (proc.brush.load() == i, juce::dontSendNotification);

    const int state = proc.captureState.load();
    capture.setButtonText (state == DrivocalProcessor::Armed ? "ARMED" : state == DrivocalProcessor::Recording ? "STOP" : "CAPTURE");
    capture.setToggleState (state != DrivocalProcessor::Idle, juce::dontSendNotification);
    play.setToggleState (proc.preview.load(), juce::dontSendNotification);
    power.setToggleState (proc.apvts.getRawParameterValue ("bypass")->load() < 0.5f, juce::dontSendNotification);
    presets.setSelectedItemIndex (proc.presetIndex.load(), juce::dontSendNotification);
    repaint();
}

void DrivocalView::showSettings()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Longitud de captura");
    for (int bars : { 1, 2, 4, 8 })
        m.addItem (bars, juce::String (bars) + " compases", true, proc.captureBars.load() == bars);
    m.addSeparator();
    m.addItem (100, juce::String::fromUTF8 ("Ajustar a rejilla 1/16 (Alt lo ignora)"), true, proc.snap.load());
    m.addItem (101, "Cargar archivo de audio...");
    m.addItem (102, "Borrar bloques");
    m.addItem (103, "Borrar audio");

    juce::Component::SafePointer<DrivocalView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (gear), [safe] (int id)
    {
        if (safe == nullptr || id == 0) return;
        auto& pr = safe->proc;
        if (id <= 8) pr.captureBars = id;
        else if (id == 100) pr.snap = ! pr.snap.load();
        else if (id == 102) pr.setRegions ({});
        else if (id == 103) pr.clearClip();
        else if (id == 101)
        {
            safe->chooser = std::make_unique<juce::FileChooser> ("Cargar voz", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe] (const juce::FileChooser& fc)
                {
                    if (safe != nullptr && fc.getResult().existsAsFile()) safe->proc.loadFile (fc.getResult());
                });
        }
    });
}

DrivocalEditor::DrivocalEditor (DrivocalProcessor& p) : AudioProcessorEditor (p), view (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (view);
    view.setBounds (0, 0, 920, 620);
    setResizable (true, true);
    setResizeLimits (736, 496, 1840, 1240);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (920.0 / 620.0);
    setSize (920, 620);
}

DrivocalEditor::~DrivocalEditor() { setLookAndFeel (nullptr); }

void DrivocalEditor::resized()
{
    view.setTransform (juce::AffineTransform::scale ((float) getWidth() / 920.0f));
}
