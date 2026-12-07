#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// rules.md "Look": soft dark, night calm: deep blue / charcoal with a soft glow.
namespace theme
{
const juce::Colour bgTop       { 0xff0e1424 };
const juce::Colour bgBottom    { 0xff161f37 };
const juce::Colour panel       { 0xff1b2442 };
const juce::Colour panelHi     { 0xff232e52 };
const juce::Colour edge        { 0xff2c3860 };
const juce::Colour text        { 0xffe3e8f4 };
const juce::Colour dim         { 0xff95a1c0 };
const juce::Colour faint       { 0xff56628a };
const juce::Colour accent      { 0xffa8bdf5 };   // moonlight
const juce::Colour glow        { 0xffbcaaf2 };   // lavender

juce::Colour layerColour (int layer);   // chords, drone, arpeggio, melody

juce::Font font (float height, bool bold = false);
} // namespace theme

class SublyteLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SublyteLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Button* createSliderButton (juce::Slider&, bool isIncrement) override;
};
