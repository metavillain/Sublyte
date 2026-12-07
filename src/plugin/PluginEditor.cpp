#include "PluginEditor.h"

#include "../engine/Sounds.h"
#include "../engine/Theory.h"
#include "Parameters.h"
#include "SampleBank.h"

namespace
{
const char* defaultHelp = "Pick a mood, roll the dice, press play, and jam along. "
                          "Right-click a control to play it from a MIDI controller.";

void setHelp (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }

// rules.md "MIDI control": what a right-click on this control assigns (Learnable.h)
void setLearn (juce::Component& c, const juce::String& target) { c.getProperties().set ("learn", target); }

void setAccent (juce::Component& c, juce::Colour colour)
{
    c.getProperties().set ("accent", (juce::int64) colour.getARGB());
}

void styleLabel (juce::Label& l, const juce::String& text, juce::Colour colour = theme::dim,
                 juce::Justification j = juce::Justification::centredLeft)
{
    l.setText (text, juce::dontSendNotification);
    l.setColour (juce::Label::textColourId, colour);
    l.setJustificationType (j);
    l.setInterceptsMouseClicks (false, false);
}

void styleKnob (juce::Slider& s, juce::Colour colour, bool bipolar)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setColour (juce::Slider::rotarySliderFillColourId, colour);
    s.setPopupDisplayEnabled (true, true, nullptr);
    s.getProperties().set ("bipolar", bipolar);
}

// What each mood is, for the help line. Same order as sub::moods.
const char* moodHelp[sub::numMoods] = {
    "Calm: a gentle major key, soft and settled.",
    "Hopeful: major with a lifted, open seventh step (mixolydian). A little brighter and quicker.",
    "Dreamy: major with a raised fourth (lydian): floating, a touch magical.",
    "Wistful: minor with a warm sixth (dorian): bittersweet.",
    "Dark: a natural minor key, slow and deep.",
    "Floating: open sus and add9 chords that never quite land. Slowest, with the biggest space.",
    "Nocturne: minor sevenths and ninths, like late-night piano.",
    "Ancient: phrygian, with its half-step above the root. Try the Biwa.",
    "Glow: warm major sevenths, leaning on the fourth chord.",
};

const char* knobParam[FineTunePanel::numKnobs] = { "blend", "tone", "attack", "release", "width", "move", "air", "shape", "space" };
const char* knobLabel[FineTunePanel::numKnobs] = { "Real / Synth", "Tone", "Attack", "Release", "Width", "Movement", "Air", "Shape", "Space" };
const char* knobHelp[FineTunePanel::numKnobs] = {
    "Real / Synth: more of the recording (left) or more of the synth (right).",
    "Tone: darker or brighter.",
    "Attack: how slowly each note fades in.",
    "Release: how long notes ring on after they end.",
    "Width: narrow or wide in stereo.",
    "Movement: vibrato and a slow drift that keeps the sound alive.",
    "Air: a breathy noise inside the synth.",
    "Shape: the synth's waveform (pads), the bridge buzz (biwa), the strike (bells).",
    "Space: how much of this layer goes into the reverb.",
};
} // namespace

// ---------------------------------------------------------------------------
void ChordCard::set (const juce::String& n, const juce::String& t, bool a, float p, bool u)
{
    if (n == name && t == notes && a == active && u == upcoming && (! a || std::abs (p - progress) < 0.002f)) return;
    name = n;
    notes = t;
    active = a;
    progress = p;
    upcoming = u;
    repaint();
}

void ChordCard::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (6.0f);
    const float corner = 14.0f;
    if (active)
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (theme::glow.withAlpha (0.05f * (float) (4 - i)));
            g.fillRoundedRectangle (b.expanded ((float) i * 2.5f), corner + (float) i * 2.0f);
        }
    g.setColour (active ? theme::panelHi : theme::panel.withAlpha (0.85f));
    g.fillRoundedRectangle (b, corner);
    g.setColour (active ? theme::accent.withAlpha (0.9f)
                        : (upcoming ? theme::glow.withAlpha (0.75f)
                                    : (isMouseOver() ? theme::accent.withAlpha (0.5f) : theme::edge)));
    g.drawRoundedRectangle (b, corner, active || upcoming ? 1.6f : 1.1f);

    g.setColour (active ? theme::text : theme::text.withAlpha (0.85f));
    g.setFont (theme::font (juce::jmin (b.getHeight() * 0.27f, b.getWidth() * 0.22f), active));
    g.drawFittedText (name, b.reduced (6.0f).toNearestInt().withTrimmedBottom ((int) (b.getHeight() * 0.22f)),
                      juce::Justification::centred, 1);

    // the chord's notes, for playing along
    g.setColour (active ? theme::accent : theme::dim);
    g.setFont (theme::font (juce::jmin (15.0f, b.getHeight() * 0.11f)));
    g.drawFittedText (notes, b.reduced (8.0f, 0.0f).toNearestInt().removeFromBottom ((int) (b.getHeight() * 0.36f))
                                 .withTrimmedBottom ((int) (b.getHeight() * 0.13f)),
                      juce::Justification::centred, 1);

    g.setFont (theme::font (12.0f));
    g.setColour (theme::faint);
    g.drawText (juce::String (index + 1), b.reduced (10.0f, 8.0f), juce::Justification::topLeft);

    if (active)
    {
        const auto bar = b.reduced (16.0f, 0.0f).removeFromBottom (14.0f).withHeight (3.0f);
        g.setColour (theme::edge);
        g.fillRoundedRectangle (bar, 1.5f);
        g.setColour (theme::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 1.5f);
    }
}

void ChordCard::mouseUp (const juce::MouseEvent& e)
{
    if (onClick && getLocalBounds().contains (e.getPosition())) onClick (index);
}

// ---------------------------------------------------------------------------
void DiceButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    // lit while a roll waits for the next bar (rules.md "MIDI control")
    const bool waiting = getToggleState();
    g.setColour ((waiting ? theme::glow : theme::accent).withAlpha (waiting ? 0.42f : (highlighted ? 0.32f : 0.22f)).brighter (down ? 0.2f : 0.0f));
    g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    g.setColour (waiting ? theme::glow : theme::accent);
    g.drawRoundedRectangle (b, b.getHeight() * 0.5f, waiting ? 2.0f : 1.4f);

    // a die with five pips
    const float s = b.getHeight() * 0.56f;
    const juce::Rectangle<float> die (b.getX() + b.getHeight() * 0.35f, b.getCentreY() - s * 0.5f, s, s);
    g.setColour (theme::text);
    g.drawRoundedRectangle (die, s * 0.2f, 1.6f);
    const float r = s * 0.09f;
    for (auto [px, py] : { std::pair { 0.27f, 0.27f }, { 0.73f, 0.27f }, { 0.5f, 0.5f }, { 0.27f, 0.73f }, { 0.73f, 0.73f } })
        g.fillEllipse (die.getX() + die.getWidth() * px - r, die.getY() + die.getHeight() * py - r, r * 2.0f, r * 2.0f);

    g.setFont (theme::font (juce::jmin (18.0f, b.getHeight() * 0.42f), true));
    g.drawText ("Roll", b.withTrimmedLeft (die.getRight() - b.getX() + 4.0f), juce::Justification::centred);
}

void LockButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const bool locked = getToggleState();
    const auto b = getLocalBounds().toFloat();
    const float h = juce::jmin (b.getHeight(), b.getWidth()) * 0.72f;
    const auto body = juce::Rectangle<float> (h * 0.78f, h * 0.52f).withCentre (b.getCentre().translated (0.0f, h * 0.2f));
    auto colour = locked ? theme::text : theme::faint;
    if (highlighted) colour = colour.brighter (0.4f);
    g.setColour (colour);
    g.fillRoundedRectangle (body, h * 0.08f);

    // the shackle: closed when locked, swung open when not
    const float r = body.getWidth() * 0.3f;
    const float cx = body.getCentreX(), top = body.getY();
    juce::Path shackle;
    const float lift = locked ? 0.0f : h * 0.14f;
    shackle.startNewSubPath (cx - r, top);
    shackle.lineTo (cx - r, top - h * 0.18f - lift);
    shackle.addCentredArc (cx, top - h * 0.18f - lift, r, r, 0.0f, -juce::MathConstants<float>::halfPi,
                           juce::MathConstants<float>::halfPi);
    shackle.lineTo (cx + r, locked ? top : top - h * 0.2f - lift);
    g.strokePath (shackle, juce::PathStrokeType (h * 0.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void PlayButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat().reduced (2.0f);
    const float d = juce::jmin (b.getWidth(), b.getHeight());
    const auto c = juce::Rectangle<float> (d, d).withCentre (b.getCentre());
    const bool playing = getToggleState();
    g.setColour (theme::accent.withAlpha (playing ? 0.35f : (highlighted ? 0.25f : 0.16f)));
    g.fillEllipse (c);
    g.setColour (theme::accent);
    g.drawEllipse (c, 1.5f);
    g.setColour (theme::text);
    const float s = d * 0.28f;
    if (playing)
    {
        g.fillRoundedRectangle (juce::Rectangle<float> (s * 1.6f, s * 1.6f).withCentre (c.getCentre()), 2.0f);
    }
    else
    {
        juce::Path tri;
        tri.addTriangle (c.getCentreX() - s * 0.6f, c.getCentreY() - s, c.getCentreX() - s * 0.6f, c.getCentreY() + s,
                         c.getCentreX() + s, c.getCentreY());
        g.fillPath (tri);
    }
}

// ---------------------------------------------------------------------------
LayerCard::LayerCard (SublyteProcessor& p, int l, std::function<void (int)> onFineTune) : proc (p), layer (l)
{
    const auto colour = theme::layerColour (l);
    const juce::String name = sub::layerName (l);

    setAccent (onSwitch, colour);
    addAndMakeVisible (onSwitch);
    onAttachment = std::make_unique<ButtonAttachment> (p.apvts, ids::layerParam (l, "on"), onSwitch);
    setHelp (onSwitch, "Turn the " + name.toLowerCase() + " on or off.");
    setLearn (onSwitch, ids::layerParam (l, "on"));

    lock.setToggleState (p.isLocked (l), juce::dontSendNotification);
    lock.onClick = [this] { proc.setLocked (layer, lock.getToggleState()); };
    addAndMakeVisible (lock);
    setHelp (lock, "Lock the " + name.toLowerCase() + " sound: the dice keep it, with your fine-tuning.");
    setLearn (lock, ids::layerParam (l, "lock"));

    for (int i = 0; i < sub::numPresets (l); ++i) sound.addItem (sub::preset (l, i).name, i + 1);
    addAndMakeVisible (sound);
    soundAttachment = std::make_unique<ComboAttachment> (p.apvts, ids::layerParam (l, "sound"), sound);
    setHelp (sound, "The " + name.toLowerCase() + " sound.");
    setLearn (sound, ids::layerParam (l, "sound"));

    level.setSliderStyle (juce::Slider::LinearHorizontal);
    level.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    level.setColour (juce::Slider::trackColourId, colour);
    addAndMakeVisible (level);
    levelAttachment = std::make_unique<SliderAttachment> (p.apvts, ids::layerParam (l, "level"), level);
    setHelp (level, name + " volume.");
    setLearn (level, ids::layerParam (l, "level"));
    styleLabel (levelLabel, "Volume");
    addAndMakeVisible (levelLabel);

    // quick knobs: the two settings that change a layer's sound the most
    for (auto [knob, label, attachment, param, text, helpText] :
         { std::tuple { &blend, &blendLabel, &blendAttachment, "blend", "Real / Synth", knobHelp[0] },
           std::tuple { &tone, &toneLabel, &toneAttachment, "tone", "Tone", knobHelp[1] } })
    {
        styleKnob (*knob, colour, true);
        addAndMakeVisible (*knob);
        *attachment = std::make_unique<SliderAttachment> (p.apvts, ids::layerParam (l, param), *knob);
        setHelp (*knob, helpText);
        setLearn (*knob, ids::layerParam (l, param));
        styleLabel (*label, text, theme::dim, juce::Justification::centred);
        label->setFont (theme::font (13.0f));
        addAndMakeVisible (*label);
    }

    if (l == sub::arpLayer)
    {
        speed.addItemList (ids::arpRateChoices, 1);
        addAndMakeVisible (speed);
        speedAttachment = std::make_unique<ComboAttachment> (p.apvts, ids::arpRate, speed);
        setHelp (speed, "How fast the arpeggio moves: slow, flowing or rippling.");
        setLearn (speed, ids::arpRate);
    }

    setAccent (fineTune, colour);
    fineTune.onClick = [onFineTune, l] { onFineTune (l); };
    addAndMakeVisible (fineTune);
    setHelp (fineTune, "Shape the " + name.toLowerCase() + " sound: tone, attack, real or synth, and more.");
}

void LayerCard::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (5.0f);
    const auto colour = theme::layerColour (layer);
    g.setColour (theme::panel.withAlpha (0.9f));
    g.fillRoundedRectangle (b, 14.0f);
    g.setColour (onSwitch.getToggleState() ? colour.withAlpha (0.45f) : theme::edge);
    g.drawRoundedRectangle (b, 14.0f, 1.2f);

    const auto head = b.reduced (14.0f * k, 10.0f * k).removeFromTop (24.0f * k);
    const float dotR = 5.0f * k;
    const juce::Point<float> dot (head.getX() + dotR, head.getCentreY());
    if (onSwitch.getToggleState() && glow > 0.01f)
        for (int i = 3; i >= 1; --i)   // a soft halo that breathes with the layer
        {
            const float r = dotR + glow * 3.5f * k * (float) i;
            g.setColour (colour.withAlpha (0.16f * glow));
            g.fillEllipse (dot.x - r, dot.y - r, r * 2.0f, r * 2.0f);
        }
    g.setColour (onSwitch.getToggleState() ? colour.interpolatedWith (juce::Colours::white, 0.35f * glow) : theme::faint);
    g.fillEllipse (dot.x - dotR, dot.y - dotR, dotR * 2.0f, dotR * 2.0f);
    g.setColour (onSwitch.getToggleState() ? theme::text : theme::dim);
    g.setFont (theme::font (17.0f * k, true));
    // the name stops short of the padlock
    g.drawFittedText (sub::layerName (layer),
                      head.withTrimmedLeft (18.0f * k).withRight ((float) lock.getX() - 4.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);
}

void LayerCard::resized()
{
    // everything scales with the card, which scales with the window
    k = juce::jlimit (0.6f, 1.8f, (float) getHeight() / 232.0f);
    auto s = [this] (float v) { return juce::roundToInt (v * k); };
    auto b = getLocalBounds().reduced (s (19), s (15));
    auto head = b.removeFromTop (s (24));
    onSwitch.setBounds (head.removeFromRight (s (48)));
    head.removeFromRight (s (4));
    lock.setBounds (head.removeFromRight (s (26)));
    b.removeFromTop (s (12));
    sound.setBounds (b.removeFromTop (s (32)));
    b.removeFromTop (s (10));
    auto row = b.removeFromTop (s (26));
    levelLabel.setBounds (row.removeFromLeft (s (58)));
    levelLabel.setFont (theme::font (15.0f * k));
    level.setBounds (row);
    b.removeFromTop (s (6));
    auto bottom = b.removeFromBottom (s (30));
    if (layer == sub::arpLayer)
    {
        // speed and fine-tune share the bottom row, so the knobs fit here too
        speed.setBounds (bottom.removeFromLeft ((bottom.getWidth() - s (6)) / 2));
        bottom.removeFromLeft (s (6));
    }
    fineTune.setBounds (bottom);
    b.removeFromBottom (s (6));

    // the quick knobs fill what is left, each with its name underneath
    const int labelH = s (16);
    blendLabel.setFont (theme::font (13.0f * k));
    toneLabel.setFont (theme::font (13.0f * k));
    const int knobSize = juce::jlimit (16, s (56), juce::jmin (b.getHeight() - labelH, b.getWidth() / 2 - s (12)));
    const int groupY = b.getY() + (b.getHeight() - knobSize - labelH) / 2;
    const int cellW = b.getWidth() / 2;
    for (auto [knob, label, i] : { std::tuple { &blend, &blendLabel, 0 }, std::tuple { &tone, &toneLabel, 1 } })
    {
        const int x = b.getX() + i * cellW;
        knob->setBounds (x + (cellW - knobSize) / 2, groupY, knobSize, knobSize);
        label->setBounds (x, groupY + knobSize, cellW, labelH);
    }
}

void LayerCard::setLevel (float peak)
{
    // peak to 0..1 over a 42 dB range; rises at once, falls gently
    const float db = 20.0f * std::log10 (std::max (peak, 1.0e-6f));
    const float target = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 42.0f);
    glow = std::max (target, glow * 0.88f);
}

// ---------------------------------------------------------------------------
FineTunePanel::FineTunePanel (SublyteProcessor& p) : proc (p)
{
    for (int k = 0; k < numKnobs; ++k)
    {
        styleKnob (knobs[k], theme::accent, true);
        addAndMakeVisible (knobs[k]);
        setHelp (knobs[k], knobHelp[k]);
        styleLabel (labels[k], knobLabel[k], theme::dim, juce::Justification::centred);
        addAndMakeVisible (labels[k]);
    }
    octave.setSliderStyle (juce::Slider::IncDecButtons);
    octave.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 40, 28);
    octave.setColour (juce::Slider::textBoxTextColourId, theme::text);
    addAndMakeVisible (octave);
    setHelp (octave, "Octave: play this layer higher or lower.");
    styleLabel (octaveLabel, "Octave", theme::dim, juce::Justification::centred);
    addAndMakeVisible (octaveLabel);

    reset.onClick = [this]
    {
        for (int k = 0; k < numKnobs; ++k)
            if (auto* param = proc.apvts.getParameter (ids::layerParam (layer, knobParam[k])))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (0.5f);
                param->endChangeGesture();
            }
        if (auto* param = proc.apvts.getParameter (ids::layerParam (layer, "octave")))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (0.0f));
            param->endChangeGesture();
        }
    };
    setHelp (reset, "Put every knob back in the middle: the sound as the preset made it.");
    addAndMakeVisible (reset);
    done.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (done);
    showLayer (0);
}

void FineTunePanel::showLayer (int l)
{
    layer = l;
    const auto colour = theme::layerColour (l);
    for (int k = 0; k < numKnobs; ++k)
    {
        attachments[k].reset();
        knobs[k].setColour (juce::Slider::rotarySliderFillColourId, colour);
        attachments[k] = std::make_unique<SliderAttachment> (proc.apvts, ids::layerParam (l, knobParam[k]), knobs[k]);
        setLearn (knobs[k], ids::layerParam (l, knobParam[k]));
    }
    octaveAttachment.reset();
    octaveAttachment = std::make_unique<SliderAttachment> (proc.apvts, ids::layerParam (l, "octave"), octave);
    setLearn (octave, ids::layerParam (l, "octave"));
    setAccent (done, colour);
    repaint();
}

void FineTunePanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (5.0f);
    const auto colour = theme::layerColour (layer);
    g.setColour (theme::panel);
    g.fillRoundedRectangle (b, 14.0f);
    g.setColour (colour.withAlpha (0.6f));
    g.drawRoundedRectangle (b, 14.0f, 1.4f);
    auto head = b.reduced (18.0f, 12.0f).removeFromTop (26.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (18.0f, true));
    g.drawText (juce::String (sub::layerName (layer)) + " sound: fine-tune", head, juce::Justification::centredLeft);
    g.setColour (theme::dim);
    g.setFont (theme::font (13.0f));
    g.drawText ("Every knob starts in the middle: the sound as the preset made it.",
                head.translated (0.0f, 22.0f), juce::Justification::centredLeft);
}

void FineTunePanel::resized()
{
    auto b = getLocalBounds().reduced (23, 17);
    auto head = b.removeFromTop (48);
    done.setBounds (head.removeFromRight (90).withSizeKeepingCentre (90, 30));
    head.removeFromRight (10);
    reset.setBounds (head.removeFromRight (170).withSizeKeepingCentre (170, 30));
    b.removeFromTop (6);

    // the octave stepper keeps a fixed width so its buttons stay side by side
    auto octaveColumn = b.removeFromRight (100);
    const int w = b.getWidth() / numKnobs;
    const int knobSize = juce::jmin (w - 8, b.getHeight() - 30);
    // each knob and its label sit together, centred in the panel's height
    const int groupY = b.getY() + (b.getHeight() - (knobSize + 26)) / 2;
    for (int k = 0; k < numKnobs; ++k)
    {
        const int x = b.getX() + k * w;
        knobs[k].setBounds (x + (w - knobSize) / 2, groupY, knobSize, knobSize);
        labels[k].setBounds (x, groupY + knobSize + 2, w, 24);
    }
    octave.setBounds (octaveColumn.getX() + 2, groupY + (knobSize - 30) / 2, 96, 30);
    octaveLabel.setBounds (octaveColumn.getX(), groupY + knobSize + 2, octaveColumn.getWidth(), 24);
}

// ---------------------------------------------------------------------------
SublyteEditor::SublyteEditor (SublyteProcessor& p)
    : AudioProcessorEditor (p), proc (p), fineTune (p)
{
    setLookAndFeel (&lookAndFeel);
    setWantsKeyboardFocus (false);

    for (int m = 0; m < sub::numMoods; ++m)
    {
        moodButtons[m].setButtonText (sub::moodName (m));
        moodButtons[m].setClickingTogglesState (false);
        moodButtons[m].onClick = [this, m] { proc.applyMood (m); };
        setHelp (moodButtons[m], juce::String (moodHelp[m]) + " Sets the scale, the tempo and the space; your chords keep their places.");
        setLearn (moodButtons[m], "mood:" + juce::String (m));
        addAndMakeVisible (moodButtons[m]);
    }

    keyBox.addItemList (dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (ids::key))->choices, 1);
    keyAttachment = std::make_unique<ComboAttachment> (p.apvts, ids::key, keyBox);
    setHelp (keyBox, "Key: moves the whole loop up or down. Pick the key you want to play in.");
    setLearn (keyBox, ids::key);
    addAndMakeVisible (keyBox);
    styleLabel (scaleLabel, "", theme::text);
    addAndMakeVisible (scaleLabel);

    playButton.onClick = [this] { proc.setPlaying (! proc.isOwnTransportPlaying()); };
    setHelp (playButton, "Play or stop the loop.");
    setLearn (playButton, ids::play);
    addAndMakeVisible (playButton);
    tempo.setSliderStyle (juce::Slider::LinearHorizontal);
    tempo.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 24);
    tempo.setTextValueSuffix (" BPM");
    tempoAttachment = std::make_unique<SliderAttachment> (p.apvts, ids::tempo, tempo);
    setHelp (tempo, "Tempo, in beats per minute.");
    setLearn (tempo, ids::tempo);
    addAndMakeVisible (tempo);
    styleLabel (dawLabel, "Follows your DAW: press play there", theme::dim, juce::Justification::centredRight);
    addChildComponent (dawLabel);

    infoButton.onClick = []
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Sublyte",
            "A calm loop synth for jamming.\n\n"
            "Recordings: VSCO 2 Community Edition by Versilian Studios, recorded by "
            "Sam Gossner and Simon Dalzell, sample cutting by Elan Hickler (Soundemote). "
            "Public domain (CC0). github.com/sgossner/VSCO-2-CE\n\n"
            "Built with JUCE. Licence: AGPLv3.\n\n" + SampleBank::report());
    };
    setHelp (infoButton, "About Sublyte, and the musicians whose recordings it plays.");
    addAndMakeVisible (infoButton);

    for (int i = 0; i < sub::maxChords; ++i)
    {
        cards[i].index = i;
        cards[i].onClick = [this] (int idx) { showChordMenu (idx); };
        setHelp (cards[i], "Click a chord to swap it for another one in this key.");
        addAndMakeVisible (cards[i]);
    }

    fewer.onClick = [this] { setParam (ids::chords, (float) juce::jmax (sub::minChords, proc.currentLoop().numChords - 1)); };
    more.onClick = [this] { setParam (ids::chords, (float) juce::jmin (sub::maxChords, proc.currentLoop().numChords + 1)); };
    for (auto* b : { &fewer, &more })
    {
        setHelp (*b, "How many chords the loop has: 2 to 8.");
        setLearn (*b, ids::chords);
        addAndMakeVisible (*b);
    }
    styleLabel (countLabel, "", theme::text, juce::Justification::centred);
    addAndMakeVisible (countLabel);

    styleLabel (barsLabel, "Bars each", theme::dim, juce::Justification::centredRight);
    addAndMakeVisible (barsLabel);
    for (int i = 0; i < 3; ++i)
    {
        barButtons[i].setButtonText (juce::String (ids::barsFromIndex (i)));
        barButtons[i].onClick = [this, i] { setParam (ids::bars, (float) i); };
        setHelp (barButtons[i], "How many bars each chord lasts.");
        setLearn (barButtons[i], ids::bars);
        addAndMakeVisible (barButtons[i]);
    }

    dice.onClick = [this] { proc.rollDice(); };
    setHelp (dice, "Roll new chords and new sounds. Locked ones stay as they are. While the loop plays, the roll lands on the next bar.");
    setLearn (dice, ids::roll);
    addAndMakeVisible (dice);
    chordLock.onClick = [this] { proc.setLocked (SublyteProcessor::chordsLock, chordLock.getToggleState()); };
    setHelp (chordLock, "Lock the chords: the dice keep them and roll only the sounds.");
    setLearn (chordLock, ids::loopLock);
    addAndMakeVisible (chordLock);
    backButton.onClick = [this] { proc.goBack(); };
    setHelp (backButton, "Back: undo the last roll. While the loop plays, on the next bar.");
    setLearn (backButton, ids::back);
    addAndMakeVisible (backButton);
    styleLabel (scaleNotes, "", theme::dim, juce::Justification::centred);
    addAndMakeVisible (scaleNotes);

    variation.setSliderStyle (juce::Slider::LinearHorizontal);
    variation.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    variationAttachment = std::make_unique<SliderAttachment> (p.apvts, ids::variation, variation);
    setHelp (variation, "Variation: how much each pass of the loop changes. The chords stay the same.");
    setLearn (variation, ids::variation);
    addAndMakeVisible (variation);
    styleLabel (variationLabel, "Variation");
    addAndMakeVisible (variationLabel);

    for (int l = 0; l < sub::numLayers; ++l)
    {
        layerCards[l] = std::make_unique<LayerCard> (p, l, [this] (int layer) { openFineTune (layer); });
        addAndMakeVisible (*layerCards[l]);
    }
    fineTune.onClose = [this] { fineTune.setVisible (false); };
    addChildComponent (fineTune);

    struct K { juce::Slider* s; juce::Label* l; const juce::String* id; const char* name; const char* help; };
    for (auto k : { K { &spaceKnob, &spaceLabel, &ids::space, "Space", "Space: how much reverb you hear." },
                    K { &sizeKnob, &sizeLabel, &ids::spaceSize, "Size", "Size of the space, from a room to a cathedral." },
                    K { &volumeKnob, &volumeLabel, &ids::volume, "Volume", "Volume of everything." } })
    {
        styleKnob (*k.s, theme::accent, false);
        addAndMakeVisible (*k.s);
        setHelp (*k.s, k.help);
        setLearn (*k.s, *k.id);
        styleLabel (*k.l, k.name, theme::dim, juce::Justification::centred);
        addAndMakeVisible (*k.l);
    }
    struct M { const juce::String* id; const char* name; const char* help; };
    const M moodKnobInfo[numMoodKnobs] = {
        { &ids::brightness, "Brightness", "Brightness: darker (left) or brighter (right), for every layer. The middle changes nothing." },
        { &ids::softness, "Softness", "Softness: quicker (left) or slower, softer swells and longer tails (right), for every layer." },
        { &ids::motion, "Motion", "Motion: stiller (left) or more vibrato and drift (right), for every layer." },
        { &ids::density, "Density", "Density: fewer arpeggio and melody notes (left), or a fuller texture (right)." },
    };
    for (int i = 0; i < numMoodKnobs; ++i)
    {
        styleKnob (moodKnobs[i], theme::glow, true);
        addAndMakeVisible (moodKnobs[i]);
        setHelp (moodKnobs[i], moodKnobInfo[i].help);
        setLearn (moodKnobs[i], *moodKnobInfo[i].id);
        styleLabel (moodKnobLabels[i], moodKnobInfo[i].name, theme::dim, juce::Justification::centred);
        addAndMakeVisible (moodKnobLabels[i]);
        moodKnobAttachments[i] = std::make_unique<SliderAttachment> (p.apvts, *moodKnobInfo[i].id, moodKnobs[i]);
    }
    spaceAttachment = std::make_unique<SliderAttachment> (p.apvts, ids::space, spaceKnob);
    sizeAttachment = std::make_unique<SliderAttachment> (p.apvts, ids::spaceSize, sizeKnob);
    volumeAttachment = std::make_unique<SliderAttachment> (p.apvts, ids::volume, volumeKnob);

    styleLabel (help, defaultHelp, theme::dim);
    help.setFont (theme::font (15.0f));
    addAndMakeVisible (help);

    addMouseListener (this, true);

    setResizable (true, true);
    setResizeLimits (860, 550, 1600, 1024);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (1000.0 / 640.0);
    setSize (1000, 640);
    timerCallback();
    startTimerHz (30);
}

SublyteEditor::~SublyteEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SublyteEditor::setParam (const juce::String& id, float plainValue)
{
    if (auto* param = proc.apvts.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
        param->endChangeGesture();
    }
}

void SublyteEditor::openFineTune (int layer)
{
    fineTune.showLayer (layer);
    fineTune.setVisible (true);
    fineTune.toFront (false);
}

void SublyteEditor::showChordMenu (int index)
{
    const auto loop = proc.currentLoop();
    sub::Chord choices[64];
    const int n = sub::chordChoices (loop, choices, 64);
    juce::PopupMenu menu;
    int lastDegree = -1;
    for (int i = 0; i < n; ++i)
    {
        if (choices[i].degree != lastDegree && lastDegree >= 0) menu.addSeparator();
        lastDegree = choices[i].degree;
        const bool current = choices[i] == loop.chords[(size_t) index];
        menu.addItem (i + 1, sub::chordName (loop, choices[i]), true, current);
    }
    sub::Chord saved[64];
    std::copy (choices, choices + n, saved);
    std::vector<sub::Chord> options (saved, saved + n);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&cards[index]),
                        [this, index, options] (int result)
                        {
                            if (result > 0 && result <= (int) options.size())
                                proc.setChord (index, options[(size_t) result - 1]);
                        });
}

void SublyteEditor::mouseEnter (const juce::MouseEvent& e)
{
    if (proc.learningTarget().isNotEmpty()) return;   // the line says what to do while learning
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("help"))
        {
            auto text = c->getProperties()["help"].toString();
            if (const auto assigned = proc.midiAssignment (learnTargetOf (c)); assigned.isNotEmpty())
                text << "  MIDI: " << assigned << ".";
            help.setText (text, juce::dontSendNotification);
            return;
        }
}

void SublyteEditor::mouseExit (const juce::MouseEvent&)
{
    if (proc.learningTarget().isEmpty()) help.setText (defaultHelp, juce::dontSendNotification);
}

// ---------------------------------------------------------------------------
// rules.md "MIDI control": right-click a control, then move a knob or press a pad

void SublyteEditor::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() || e.eventComponent == nullptr) return;
    // the control itself, or the control a part of it belongs to
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("learn"))
        {
            showLearnMenu (*c, c->getProperties()["learn"].toString());
            return;
        }
}

juce::String SublyteEditor::targetName (const juce::String& target) const
{
    if (target.startsWith ("mood:"))
        return "the " + juce::String (sub::moodName (target.fromFirstOccurrenceOf (":", false, false).getIntValue())) + " mood";
    if (auto* param = proc.apvts.getParameter (target)) return param->getName (64);
    return target;
}

void SublyteEditor::showLearnMenu (juce::Component& control, const juce::String& target)
{
    if (! proc.isLearnable (target)) return;
    const auto assigned = proc.midiAssignment (target);
    const bool learning = proc.learningTarget() == target;
    juce::PopupMenu menu;
    menu.addSectionHeader (targetName (target) + ": " + (assigned.isNotEmpty() ? assigned : juce::String ("no MIDI control")));
    menu.addItem (1, learning ? "Stop learning" : (assigned.isNotEmpty() ? "Learn another MIDI control" : "Learn MIDI"));
    if (assigned.isNotEmpty()) menu.addItem (2, "Forget " + assigned);
    juce::Component::SafePointer<juce::Component> safeControl (&control);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&control),
                        [this, target, learning, safeControl] (int result)
                        {
                            if (result == 1 && learning)
                            {
                                proc.stopLearning();
                            }
                            else if (result == 1)
                            {
                                beginLearning (target, safeControl.getComponent());
                            }
                            else if (result == 2)
                            {
                                proc.forgetMidi (target);
                                help.setText ("Forgotten: " + targetName (target) + " has no MIDI control now.", juce::dontSendNotification);
                            }
                            timerCallback();
                        });
}

void SublyteEditor::beginLearning (const juce::String& target, juce::Component* control)
{
    proc.startLearning (target);
    learningControl = control;
    timerCallback();
}

void SublyteEditor::learnMidi (const juce::String& target)
{
    std::function<juce::Component* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Component*
    {
        for (auto* child : c.getChildren())
        {
            if (child->getProperties()["learn"].toString() == target) return child;
            if (auto* found = find (*child)) return found;
        }
        return nullptr;
    };
    beginLearning (target, find (*this));
}

void SublyteEditor::showLearningHelp()
{
    const auto target = proc.learningTarget();
    if (target.isNotEmpty())
    {
        const bool knob = proc.apvts.getParameter (target) != nullptr
                          && dynamic_cast<juce::AudioParameterBool*> (proc.apvts.getParameter (target)) == nullptr;
        help.setText ("Learning MIDI for " + targetName (target) + ": "
                          + (knob ? "move a knob or fader on your controller." : "press a pad or button on your controller.")
                          + " Right-click it again to stop.",
                      juce::dontSendNotification);
    }
    else if (lastLearning.isNotEmpty())
    {
        const auto assigned = proc.midiAssignment (lastLearning);
        help.setText (assigned.isNotEmpty() ? targetName (lastLearning) + " now follows " + assigned + "." : juce::String (defaultHelp),
                      juce::dontSendNotification);
    }
}

void SublyteEditor::paintOverChildren (juce::Graphics& g)
{
    // the control that is learning glows, breathing, until it has its MIDI control
    if (proc.learningTarget().isEmpty() || learningControl == nullptr) return;
    for (auto* c = learningControl.getComponent(); c != this; c = c->getParentComponent())
        if (c == nullptr || ! c->isVisible()) return;   // on a page that is closed now
    const auto r = getLocalArea (learningControl->getParentComponent(), learningControl->getBounds()).toFloat().expanded (3.0f);
    const float a = 0.55f + 0.45f * std::sin (learnPulse);
    g.setColour (theme::glow.withAlpha (0.12f * a));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (theme::glow.withAlpha (0.9f * a));
    g.drawRoundedRectangle (r, 8.0f, 2.0f);
}

void SublyteEditor::timerCallback()
{
    const auto loop = proc.currentLoop();
    const auto& st = proc.status();
    const int active = st.chord.load();
    const float progress = st.chordProgress.load();
    // the next chord glows during the last beat of this one
    const double beatsPerChord = loop.barsPerChord * 4.0;
    const int upcoming = active >= 0 && progress >= (float) (1.0 - 1.0 / beatsPerChord) ? (active + 1) % loop.numChords : -1;
    for (int i = 0; i < sub::maxChords; ++i)
    {
        cards[i].setVisible (i < loop.numChords);
        const auto& chord = loop.chords[(size_t) i];
        int tones[5];
        const int nt = sub::chordTones (loop, chord, tones);
        juce::StringArray notes;
        for (int t = 0; t < nt; ++t) notes.addIfNotAlreadyThere (sub::noteName (loop, (loop.key + tones[t]) % 12));
        cards[i].set (sub::chordName (loop, chord), notes.joinIntoString ("  "), i == active, progress,
                      i == upcoming && upcoming != active);
    }
    juce::StringArray scaleNames;
    for (int pc = 0; pc < 12; ++pc)
        if (const int n = (loop.key + pc) % 12; sub::inScale (loop, n)) scaleNames.add (sub::noteName (loop, n));
    scaleNotes.setText ("Notes in " + juce::String (sub::keyName (loop)) + ":   " + scaleNames.joinIntoString ("   "),
                        juce::dontSendNotification);
    chordLock.setToggleState (proc.isLocked (SublyteProcessor::chordsLock), juce::dontSendNotification);
    for (int l = 0; l < sub::numLayers; ++l)
        layerCards[l]->lock.setToggleState (proc.isLocked (l), juce::dontSendNotification);
    backButton.setEnabled (proc.canGoBack());
    // a roll or Back waiting for the next bar
    dice.setToggleState (proc.waiting() == SublyteProcessor::Waiting::roll, juce::dontSendNotification);
    backButton.setToggleState (proc.waiting() == SublyteProcessor::Waiting::back, juce::dontSendNotification);

    // MIDI learn: the help line and the glow
    const auto learning = proc.learningTarget();
    if (learning != lastLearning)
    {
        showLearningHelp();
        lastLearning = learning;
        repaint();
    }
    if (learning.isNotEmpty())
    {
        learnPulse += 0.18f;
        repaint();
    }
    if (loop.numChords != lastChordCount)
    {
        lastChordCount = loop.numChords;
        layoutCards (cardArea);
    }
    countLabel.setText (juce::String (loop.numChords) + " chords", juce::dontSendNotification);
    scaleLabel.setText (sub::keyName (loop), juce::dontSendNotification);
    for (int m = 0; m < sub::numMoods; ++m) moodButtons[m].setToggleState (m == loop.mood, juce::dontSendNotification);
    const int barsIndex = loop.barsPerChord == 1 ? 0 : (loop.barsPerChord == 2 ? 1 : 2);
    for (int i = 0; i < 3; ++i) barButtons[i].setToggleState (i == barsIndex, juce::dontSendNotification);

    const bool host = proc.hostControlsTransport();
    if (host != lastHostTransport)
    {
        lastHostTransport = host;
        playButton.setVisible (! host);
        tempo.setVisible (! host);
        dawLabel.setVisible (host);
    }
    playButton.setToggleState (proc.isOwnTransportPlaying(), juce::dontSendNotification);
    for (int l = 0; l < sub::numLayers; ++l)
    {
        layerCards[l]->setLevel (st.layerLevel[l].load (std::memory_order_relaxed));
        layerCards[l]->repaint();
    }
}

void SublyteEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (theme::bgTop, 0.0f, 0.0f, theme::bgBottom, 0.0f, b.getHeight(), false));
    g.fillAll();

    // a soft moon glow behind the loop
    const auto glowCentre = cardArea.toFloat().getCentre();
    g.setGradientFill (juce::ColourGradient (theme::glow.withAlpha (0.10f), glowCentre.x, glowCentre.y,
                                             theme::glow.withAlpha (0.0f), glowCentre.x + b.getWidth() * 0.45f, glowCentre.y, true));
    g.fillRect (b);

    // a few faint stars, always in the same places
    juce::Random r (7);
    for (int i = 0; i < 40; ++i)
    {
        const float x = r.nextFloat() * b.getWidth(), y = r.nextFloat() * b.getHeight() * 0.45f;
        const float s = 0.8f + r.nextFloat() * 1.4f;
        g.setColour (theme::text.withAlpha (0.08f + r.nextFloat() * 0.12f));
        g.fillEllipse (x, y, s, s);
    }

    g.setColour (theme::text);
    g.setFont (theme::font (30.0f * scale).withExtraKerningFactor (0.12f));
    g.drawText ("sublyte", juce::Rectangle<float> (22.0f * scale, 14.0f * scale, 200.0f * scale, 44.0f * scale),
                juce::Justification::centredLeft);
}

void SublyteEditor::layoutCards (juce::Rectangle<int> area)
{
    const int n = juce::jmax (1, proc.currentLoop().numChords);
    const int w = juce::jmin (180, area.getWidth() / n);
    auto row = area.withSizeKeepingCentre (w * n, area.getHeight());
    for (int i = 0; i < n; ++i) cards[i].setBounds (row.removeFromLeft (w));
}

void SublyteEditor::resized()
{
    scale = (float) getHeight() / 640.0f;
    auto s = [this] (float v) { return juce::roundToInt (v * scale); };
    auto area = getLocalBounds().reduced (s (20), s (14));

    // header: title (painted) | key + scale | transport | info
    auto header = area.removeFromTop (s (44));
    header.removeFromLeft (s (150));
    infoButton.setBounds (header.removeFromRight (s (32)).withSizeKeepingCentre (s (30), s (30)));
    header.removeFromRight (s (10));
    auto transport = header.removeFromRight (s (210));
    dawLabel.setBounds (transport);
    playButton.setBounds (transport.removeFromLeft (s (44)));
    transport.removeFromLeft (s (8));
    tempo.setBounds (transport.withSizeKeepingCentre (transport.getWidth(), s (30)));
    header.removeFromRight (s (12));
    auto keyArea = header.removeFromRight (s (190));
    keyBox.setBounds (keyArea.removeFromLeft (s (86)).withSizeKeepingCentre (s (86), s (32)));
    keyArea.removeFromLeft (s (8));
    scaleLabel.setBounds (keyArea);
    scaleLabel.setFont (theme::font (16.0f * scale));

    // the moods, in a row of their own
    area.removeFromTop (s (8));
    auto moodRow = area.removeFromTop (s (34));
    const int moodW = juce::jmin (s (104), moodRow.getWidth() / sub::numMoods);
    auto moods = moodRow.withSizeKeepingCentre (moodW * sub::numMoods, s (32));
    for (auto& m : moodButtons) m.setBounds (moods.removeFromLeft (moodW).reduced (s (3), 0));
    area.removeFromTop (s (8));

    // the loop: chord cards, then its controls
    cardArea = area.removeFromTop (s (128));
    layoutCards (cardArea);
    area.removeFromTop (s (8));
    auto controls = area.removeFromTop (s (40));
    // sized to what it holds: - count + | label | 1 2 4
    auto left = controls.removeFromLeft (s (34 + 80 + 34 + 16 + 70 + 4 + 3 * 36));
    fewer.setBounds (left.removeFromLeft (s (34)).withSizeKeepingCentre (s (34), s (32)));
    countLabel.setBounds (left.removeFromLeft (s (80)));
    more.setBounds (left.removeFromLeft (s (34)).withSizeKeepingCentre (s (34), s (32)));
    left.removeFromLeft (s (16));
    barsLabel.setBounds (left.removeFromLeft (s (70)));
    left.removeFromLeft (s (4));
    for (auto& b : barButtons) b.setBounds (left.removeFromLeft (s (36)).withSizeKeepingCentre (s (32), s (32)));
    auto right = controls.removeFromRight (s (310));
    variationLabel.setBounds (right.removeFromLeft (s (80)));
    variation.setBounds (right.reduced (0, s (6)));
    // centre: [lock] (Roll) [Back]
    auto centre = controls.withSizeKeepingCentre (s (30 + 8 + 150 + 8 + 74), controls.getHeight());
    chordLock.setBounds (centre.removeFromLeft (s (30)).withSizeKeepingCentre (s (30), s (30)));
    centre.removeFromLeft (s (8));
    dice.setBounds (centre.removeFromLeft (s (150)).withSizeKeepingCentre (s (150), s (42)));
    centre.removeFromLeft (s (8));
    backButton.setBounds (centre.withSizeKeepingCentre (s (74), s (32)));

    // the notes of the scale, for soloing over the loop
    scaleNotes.setBounds (area.removeFromTop (s (30)));
    scaleNotes.setFont (theme::font (15.0f * scale));
    auto footer = area.removeFromBottom (s (86));
    auto layers = area;
    const int lw = layers.getWidth() / sub::numLayers;
    for (int l = 0; l < sub::numLayers; ++l)
        layerCards[l]->setBounds (layers.withX (layers.getX() + l * lw).withWidth (lw));
    fineTune.setBounds (layers);

    footer.removeFromTop (s (6));
    auto place = [&s] (juce::Slider& knob, juce::Label& label, juce::Rectangle<int> cell)
    {
        label.setBounds (cell.removeFromBottom (s (20)));
        knob.setBounds (cell.withSizeKeepingCentre (s (54), s (54)));
    };
    for (int i = 0; i < numMoodKnobs; ++i)
        place (moodKnobs[i], moodKnobLabels[i], footer.removeFromLeft (s (76)));
    for (auto [knob, label] : { std::pair { &volumeKnob, &volumeLabel }, { &sizeKnob, &sizeLabel }, { &spaceKnob, &spaceLabel } })
        place (*knob, *label, footer.removeFromRight (s (70)));
    footer = footer.reduced (s (16), 0);
    help.setBounds (footer.withSizeKeepingCentre (footer.getWidth(), s (46)));
}
