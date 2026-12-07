#include "Theme.h"

#include "Learnable.h"

namespace theme
{
juce::Colour layerColour (int layer)
{
    static const juce::Colour colours[] = { juce::Colour (0xffa8bdf5), juce::Colour (0xff86bfb2),
                                            juce::Colour (0xffe6c88f), juce::Colour (0xffdca9cc) };
    return colours[juce::jlimit (0, 3, layer)];
}

juce::Font font (float height, bool bold)
{
    auto options = juce::FontOptions (height);
    if (bold) options = options.withStyle ("Bold");
    return juce::Font (options);
}
} // namespace theme

SublyteLookAndFeel::SublyteLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, theme::bgTop);
    setColour (juce::Label::textColourId, theme::text);
    setColour (juce::TextButton::textColourOffId, theme::text);
    setColour (juce::TextButton::textColourOnId, theme::text);
    setColour (juce::TextButton::buttonColourId, theme::panel);
    setColour (juce::TextButton::buttonOnColourId, theme::panelHi);
    setColour (juce::ComboBox::textColourId, theme::text);
    setColour (juce::ComboBox::backgroundColourId, theme::panel);
    setColour (juce::ComboBox::outlineColourId, theme::edge);
    setColour (juce::ComboBox::arrowColourId, theme::dim);
    setColour (juce::PopupMenu::backgroundColourId, theme::panel);
    setColour (juce::PopupMenu::textColourId, theme::text);
    setColour (juce::PopupMenu::headerTextColourId, theme::dim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::accent.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId, theme::text);
    setColour (juce::Slider::textBoxTextColourId, theme::dim);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::rotarySliderFillColourId, theme::accent);
    setColour (juce::Slider::trackColourId, theme::accent);
    setColour (juce::AlertWindow::backgroundColourId, theme::panel);
    setColour (juce::AlertWindow::textColourId, theme::text);
    setColour (juce::AlertWindow::outlineColourId, theme::edge);
}

void SublyteLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                           float start, float end, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float thickness = juce::jmax (2.5f, radius * 0.14f);
    const float arcRadius = radius - thickness;
    const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, start, end, true);
    g.setColour (theme::edge);
    g.strokePath (track, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Knobs whose middle means "as made" fill from the middle out.
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float from = bipolar ? (start + end) * 0.5f : start;
    const float to = start + pos * (end - start);
    if (std::abs (to - from) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
        g.setColour (colour.withAlpha (0.25f));
        g.strokePath (value, juce::PathStrokeType (thickness * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour);
        g.strokePath (value, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float knob = arcRadius - thickness * 1.6f;
    g.setColour (theme::panelHi);
    g.fillEllipse (centre.x - knob, centre.y - knob, knob * 2.0f, knob * 2.0f);
    const juce::Point<float> tip (centre.x + (knob - 3.0f) * std::sin (to), centre.y - (knob - 3.0f) * std::cos (to));
    g.setColour (theme::text.withAlpha (0.9f));
    g.drawLine ({ centre.getPointOnCircumference (knob * 0.35f, to), tip }, juce::jmax (1.5f, thickness * 0.6f));
}

void SublyteLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                           juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0.0f, 0.0f, style, s);
        return;
    }
    const float cy = (float) y + (float) h * 0.5f;
    const float track = juce::jmax (3.0f, (float) h * 0.14f);
    const auto colour = s.findColour (juce::Slider::trackColourId);
    g.setColour (theme::edge);
    g.fillRoundedRectangle ((float) x, cy - track * 0.5f, (float) w, track, track * 0.5f);
    g.setColour (colour);
    g.fillRoundedRectangle ((float) x, cy - track * 0.5f, pos - (float) x, track, track * 0.5f);
    const float r = juce::jmax (6.0f, (float) h * 0.28f);
    g.setColour (colour.withAlpha (0.25f));
    g.fillEllipse (pos - r * 1.6f, cy - r * 1.6f, r * 3.2f, r * 3.2f);
    g.setColour (theme::text);
    g.fillEllipse (pos - r, cy - r, r * 2.0f, r * 2.0f);
}

void SublyteLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    const auto bounds = b.getLocalBounds().toFloat().reduced (1.0f);
    const float corner = juce::jmin (bounds.getHeight() * 0.5f, 10.0f);
    const auto accent = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"])
                                                               : theme::accent;
    auto fill = b.getToggleState() ? accent.withAlpha (0.22f) : theme::panel;
    if (highlighted) fill = fill.brighter (0.12f);
    if (down) fill = fill.brighter (0.2f);
    g.setColour (fill);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (b.getToggleState() ? accent.withAlpha (0.9f) : theme::edge);
    g.drawRoundedRectangle (bounds, corner, 1.2f);
}

void SublyteLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (theme::font (juce::jmin (16.0f, (float) b.getHeight() * 0.48f)));
    g.setColour (b.isEnabled() ? theme::text : theme::faint);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}

void SublyteLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    // a small on / off switch
    const auto area = b.getLocalBounds().toFloat();
    const float h = juce::jmin (area.getHeight(), 18.0f), w = h * 1.8f;
    const juce::Rectangle<float> pill (area.getRight() - w, area.getCentreY() - h * 0.5f, w, h);
    const auto colour = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"])
                                                               : theme::accent;
    const bool on = b.getToggleState();
    g.setColour (on ? colour.withAlpha (0.55f) : theme::edge.brighter (highlighted ? 0.15f : 0.0f));
    g.fillRoundedRectangle (pill, h * 0.5f);
    const float d = h - 4.0f;
    g.setColour (on ? theme::text : theme::dim);
    g.fillEllipse (on ? pill.getRight() - d - 2.0f : pill.getX() + 2.0f, pill.getY() + 2.0f, d, d);
    if (b.getButtonText().isNotEmpty())
    {
        g.setFont (theme::font (13.0f));
        g.setColour (theme::dim);
        g.drawText (b.getButtonText(), area.withRight (pill.getX() - 6.0f), juce::Justification::centredRight);
    }
}

void SublyteLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f);
    g.setColour (box.isMouseOver (true) ? theme::panelHi : theme::panel);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (theme::edge);
    g.drawRoundedRectangle (bounds, 8.0f, 1.2f);
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.5f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (theme::dim);
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font SublyteLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return theme::font (juce::jmin (16.0f, (float) box.getHeight() * 0.5f));
}

void SublyteLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font SublyteLookAndFeel::getPopupMenuFont() { return theme::font (15.0f); }

juce::PopupMenu::Options SublyteLookAndFeel::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
{
    // rules.md "Phones and tablets": a long list spreads into columns on a short
    // touch screen, where a scrolling menu is hard to use
    auto options = LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label);
    return touch::screenIsTouch() ? options.withMaximumNumColumns (3) : options;
}

void SublyteLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (theme::panel);
    g.setColour (theme::edge);
    g.drawRect (0, 0, w, h, 1);
}

juce::Font SublyteLookAndFeel::getLabelFont (juce::Label& label)
{
    return theme::font ((float) juce::jmin (15, label.getHeight() - 2));
}

juce::Button* SublyteLookAndFeel::createSliderButton (juce::Slider&, bool isIncrement)
{
    // a right-click on a stepper's + or - assigns MIDI to the stepper (rules.md
    // "MIDI control") instead of stepping it
    return new Learnable<juce::TextButton> (isIncrement ? "+" : "-", juce::String());
}
