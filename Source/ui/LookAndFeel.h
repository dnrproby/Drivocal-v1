#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
const juce::Colour bg { 0xff1a1d24 }, panel { 0xff232730 }, border { 0xff3a404c },
                   text { 0xffd5d9e0 }, dim { 0xff8b919d }, cyan { 0xff00e5ff };

inline juce::Colour fxColour (int i)
{
    static const juce::uint32 c[] = { 0xff00e5ff, 0xffff2a85, 0xff39ff14, 0xffff9100, 0xff9d4edd, 0xff2979ff, 0xffe0f7fa };
    return juce::Colour (c[juce::jlimit (0, 6, i)]);
}
inline const char* fxName (int i)
{
    static const char* n[] = { "THROW", "REVERSE", "STUTTER", "TAPE", "DEMON", "DOUBLER", "PHONE" };
    return n[juce::jlimit (0, 6, i)];
}
inline juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
};
}
