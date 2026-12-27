#include "LookAndFeel.h"

namespace ui
{
LookAndFeel::LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, bg);
    setColour (juce::ComboBox::outlineColourId, border);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, border);
    setColour (juce::ScrollBar::thumbColourId, border.brighter (0.3f));
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float a0, float a1, juce::Slider& s)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4);
    const auto c = area.getCentre();
    const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 3.0f;
    const float angle = a0 + pos * (a1 - a0);
    const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);

    auto arc = [&] (float to, juce::Colour col, float width)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, r, r, 0, a0, to, true);
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc (a1, border, 3.5f);
    arc (angle, colour.withAlpha (0.25f), 8.0f); // halo neón
    arc (angle, colour, 3.5f);

    const float k = r - 7.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a505c), c.x, c.y - k, bg, c.x, c.y + k, false));
    g.fillEllipse (c.x - k, c.y - k, 2 * k, 2 * k);
    g.setColour (colour);
    g.drawLine ({ c.getPointOnCircumference (k * 0.35f, angle), c.getPointOnCircumference (k * 0.8f, angle) }, 3.0f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1);
    const auto accent = b.findColour (juce::TextButton::textColourOnId);
    const bool on = b.getToggleState();
    g.setColour (on ? accent.withAlpha (0.2f) : panel.brighter (down ? 0.2f : (over ? 0.1f : 0.0f)));
    g.fillRoundedRectangle (r, 6);
    g.setColour (on ? accent : border);
    g.drawRoundedRectangle (r, 6, on ? 1.6f : 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool led = b.getProperties()["led"];
    const auto accent = b.findColour (juce::TextButton::textColourOnId);
    auto r = b.getLocalBounds();
    if (led)
    {
        g.setColour (accent.withAlpha (b.getToggleState() ? 1.0f : 0.6f));
        g.fillRoundedRectangle ((float) r.getX() + 10, (float) r.getCentreY() - 3, 14, 6, 3);
        r.removeFromLeft (20);
    }
    g.setColour (led || b.getToggleState() ? accent : text);
    g.setFont (font (13.0f, true));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}
}
