#include "WaveformView.h"

WaveformView::WaveformView (DrivocalProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (scroll);
    scroll.setRangeLimits (0.0, 1.0);
    scroll.addListener (this);
    addChildComponent (markerEditor);
    markerEditor.setTextToShowWhenEmpty ("palabra + Enter", ui::dim);
    markerEditor.onReturnKey = [this]
    {
        if (markerEditor.getText().isNotEmpty()) proc.addMarker ({ markerBeat, markerEditor.getText().toUpperCase() });
        markerEditor.setVisible (false);
    };
    markerEditor.onEscapeKey = [this] { markerEditor.setVisible (false); };
    updateScroll();
}

juce::Rectangle<float> WaveformView::plot() const
{
    return getLocalBounds().toFloat().reduced (8, 0).withTrimmedBottom (14);
}
void WaveformView::resized() { scroll.setBounds (8, getHeight() - 10, getWidth() - 16, 8); }

float WaveformView::beatToX (double beat) const
{
    const auto r = plot();
    return r.getX() + (float) ((beat / proc.clipBeats() - viewStart) / viewSize) * r.getWidth();
}

double WaveformView::xToBeat (float x, bool snapped) const
{
    const auto r = plot();
    const double len = proc.clipBeats();
    double beat = (viewStart + (x - r.getX()) / r.getWidth() * viewSize) * len;
    if (snapped && proc.snap.load()) beat = std::round (beat * 4.0) / 4.0; // rejilla 1/16
    return juce::jlimit (0.0, len, beat);
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto r = plot();
    const auto clip = proc.getClip();
    const double len = proc.clipBeats();
    const int bar = proc.beatsPerBar.load();
    const float top = 22.0f, mid = (top + r.getBottom()) * 0.5f, half = (r.getBottom() - top) * 0.38f;

    g.saveState();
    g.reduceClipRegion (r.toNearestInt());

    // Regla y rejilla
    g.setFont (ui::font (11.0f));
    const int firstBar = clip ? (int) std::floor (clip->startPpq / bar) : 0;
    for (int b = 0; b <= (int) std::ceil (len); ++b)
    {
        const float x = beatToX (b);
        g.setColour (ui::border.withAlpha (b % bar == 0 ? 1.0f : 0.5f));
        g.drawVerticalLine ((int) x, b % bar == 0 ? 2.0f : 14.0f, r.getBottom());
        g.setColour (ui::dim);
        g.drawText (juce::String (firstBar + b / bar + 1) + "." + juce::String (b % bar + 1),
                    (int) x + 4, 2, 50, 14, juce::Justification::left);
    }
    g.setColour (ui::border);
    g.drawHorizontalLine ((int) top, r.getX(), r.getRight());
    g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());

    auto regions = proc.getRegions();
    if (dragging && (tool == Brush || tool == Eraser))
        regions.push_back ({ juce::jmin (dragStart, dragEnd), juce::jmax (dragStart, dragEnd),
                             tool == Brush ? proc.brush.load() : 6 });

    for (int i = 0; i < (int) regions.size(); ++i)
    {
        const auto& reg = regions[(size_t) i];
        const float x0 = beatToX (reg.start), x1 = beatToX (reg.end);
        const auto c = ui::fxColour (reg.effect);
        g.setColour (c.withAlpha (i == selected ? 0.32f : 0.15f));
        g.fillRect (x0, top, x1 - x0, r.getBottom() - top);
        const float dashes[] = { 5.0f, 4.0f };
        g.setColour (c);
        g.drawDashedLine ({ x0, top, x0, r.getBottom() }, dashes, 2, 1.5f);
        g.drawDashedLine ({ x1, top, x1, r.getBottom() }, dashes, 2, 1.5f);
        g.setFont (ui::font (13.0f, true));
        g.drawText (ui::fxName (reg.effect), juce::Rectangle<float> (x0, r.getBottom() - 24, x1 - x0, 20),
                    juce::Justification::centred);
    }

    if (clip != nullptr)
    {
        const double samplesPerPixel = clip->audio.size() * viewSize / r.getWidth();
        const double first = clip->audio.size() * viewStart;
        const int stride = juce::jmax (1, (int) samplesPerPixel / 64);
        for (int px = 0; px < (int) r.getWidth(); ++px)
        {
            const int a = (int) (first + px * samplesPerPixel);
            const int b = juce::jmin (clip->audio.size(), (int) (first + (px + 1) * samplesPerPixel) + 1);
            float peak = 0;
            for (int i = juce::jmax (0, a); i < b; i += stride)
                peak = juce::jmax (peak, std::abs (clip->audio.ch[0][(size_t) i]), std::abs (clip->audio.ch[1][(size_t) i]));
            const float x = r.getX() + px;
            const double beat = xToBeat (x, false);
            auto colour = juce::Colour (0xffaab0ba);
            for (const auto& reg : regions)
                if (beat >= reg.start && beat < reg.end) colour = ui::fxColour (reg.effect);
            const float h = juce::jmax (0.5f, juce::jmin (1.0f, peak) * half);
            g.setColour (colour);
            g.drawVerticalLine ((int) x, mid - h, mid + h);
        }
    }
    else
    {
        g.setColour (ui::dim);
        g.setFont (ui::font (15.0f));
        const int state = proc.captureState.load();
        g.drawText (state == DrivocalProcessor::Armed ? juce::String::fromUTF8 ("Armado: dale Play en el DAW")
                    : state == DrivocalProcessor::Recording ? juce::String ("Grabando...")
                    : juce::String::fromUTF8 ("Pulsa CAPTURE y dale Play, o suelta aquí un WAV"),
                    r, juce::Justification::centred);
    }

    g.setFont (ui::font (11.0f, true));
    for (const auto& m : proc.getMarkers())
    {
        const juce::Rectangle<float> box (beatToX (m.beat), top + 5, 12.0f + 8.0f * m.text.length(), 17);
        g.setColour (ui::border);
        g.fillRoundedRectangle (box, 3);
        g.setColour (ui::text);
        g.drawText (m.text, box, juce::Justification::centred);
    }

    if (const double head = proc.playheadBeat.load(); head >= 0 && head <= len)
    {
        g.setColour (juce::Colours::white);
        g.drawVerticalLine ((int) beatToX (head), top, r.getBottom());
    }
    g.restoreState();
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (proc.getClip() == nullptr) return;
    const bool snapped = ! e.mods.isAltDown();
    dragStart = dragEnd = xToBeat (e.position.x, snapped);
    const double raw = xToBeat (e.position.x, false);

    if (tool == Split) { proc.splitAt (dragStart); return; }
    if (tool == Select)
    {
        selected = -1;
        const auto list = proc.getRegions();
        for (int i = 0; i < (int) list.size(); ++i)
            if (raw >= list[(size_t) i].start && raw < list[(size_t) i].end)
            {
                selected = i;
                original = list[(size_t) i];
                dragStart = raw;
            }
    }
    dragging = true;
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    dragEnd = xToBeat (e.position.x, ! e.mods.isAltDown() && tool != Select);
    if (tool == Select && selected >= 0)
    {
        auto list = proc.getRegions();
        if (selected >= (int) list.size()) return;
        double delta = dragEnd - dragStart;
        if (proc.snap.load() && ! e.mods.isAltDown()) delta = std::round (delta * 4.0) / 4.0;
        delta = juce::jlimit (-original.start, proc.clipBeats() - original.end, delta);
        list[(size_t) selected] = { original.start + delta, original.end + delta, original.effect };
        proc.setRegions (list);
    }
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    const double a = juce::jmin (dragStart, dragEnd), b = juce::jmax (dragStart, dragEnd);
    if (tool == Brush && b - a > 0.01)  proc.paintRegion ({ a, b, proc.brush.load() });
    if (tool == Eraser && b - a > 0.01) proc.eraseRange (a, b);
    if (tool == Select && selected >= 0)
    {
        // Al soltar, el bloque movido recorta a los que solape
        auto list = proc.getRegions();
        if (selected < (int) list.size())
        {
            const auto moved = list[(size_t) selected];
            list.erase (list.begin() + selected);
            proc.setRegions (list);
            proc.paintRegion (moved);
            selected = (int) proc.getRegions().size() - 1;
        }
    }
    repaint();
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.y > 52 || proc.getClip() == nullptr) return;
    markerBeat = xToBeat (e.position.x, false);
    markerEditor.setBounds (juce::jlimit (0, getWidth() - 130, (int) e.position.x), 24, 130, 22);
    markerEditor.clear();
    markerEditor.setVisible (true);
    markerEditor.grabKeyboardFocus();
}

bool WaveformView::keyPressed (const juce::KeyPress& k)
{
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && selected >= 0)
    {
        auto list = proc.getRegions();
        if (selected < (int) list.size()) list.erase (list.begin() + selected);
        proc.setRegions (list);
        selected = -1;
        repaint();
        return true;
    }
    return false;
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown()) // Ctrl/Cmd + rueda = zoom
    {
        const double at = (e.position.x - plot().getX()) / plot().getWidth();
        const double anchor = viewStart + at * viewSize;
        viewSize = juce::jlimit (0.05, 1.0, viewSize * (w.deltaY > 0 ? 0.85 : 1.18));
        viewStart = anchor - at * viewSize;
    }
    else
        viewStart -= w.deltaY * viewSize * 0.5;
    updateScroll();
}

void WaveformView::updateScroll()
{
    viewStart = juce::jlimit (0.0, 1.0 - viewSize, viewStart);
    scroll.setCurrentRange (viewStart, viewSize, juce::dontSendNotification);
    repaint();
}

void WaveformView::scrollBarMoved (juce::ScrollBar*, double start) { viewStart = start; repaint(); }

bool WaveformView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg");
}
void WaveformView::filesDropped (const juce::StringArray& files, int, int)
{
    if (! files.isEmpty()) proc.loadFile (juce::File (files[0]));
    repaint();
}
