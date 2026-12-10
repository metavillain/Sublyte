#include "PluginEditor.h"

#include "../engine/Sounds.h"
#include "../engine/Theory.h"
#include "Parameters.h"
#include "SampleBank.h"

namespace
{
juce::String defaultHelp()
{
    return touch::screenIsTouch() ? "Pick a mood, roll the dice, press play, and jam along. "
                                    "Press and hold a control to play it from a MIDI controller."
                                  : "Pick a mood, roll the dice, press play, and jam along. "
                                    "Right-click a control to play it from a MIDI controller.";
}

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
    if (onClick && getLocalBounds().contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown()) onClick (index);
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

    addAndMakeVisible (sound);
    // an item's id is its preset index + 1, whichever items the menu leaves out
    soundBinding = std::make_unique<juce::ParameterAttachment> (
        *p.apvts.getParameter (ids::layerParam (l, "sound")),
        [this] (float value)
        {
            soundNow = juce::jlimit (0, sub::numPresets (layer) - 1, (int) std::lround (value));
            refreshSoundMenu();
        });
    sound.onChange = [this]
    {
        if (const int id = sound.getSelectedId(); id > 0 && id - 1 != soundNow)
            soundBinding->setValueAsCompleteGesture ((float) (id - 1));
    };
    soundBinding->sendInitialUpdate();
    setHelp (sound, "The " + name.toLowerCase() + " sound. The Instruments panel chooses which ones are here.");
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

    // the name: on its own line on a phone, beside the padlock on the desktop
    const auto head = phone ? nameArea : b.reduced (14.0f * k, 10.0f * k).removeFromTop (24.0f * k);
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
                      (phone ? head.withTrimmedLeft (18.0f * k) : head.withTrimmedLeft (18.0f * k).withRight ((float) lock.getX() - 4.0f)).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);
}

void LayerCard::setPhone (bool shouldBePhone, float pointScale)
{
    if (phone == shouldBePhone && pk == pointScale) return;
    phone = shouldBePhone;
    pk = pointScale;
    resized();
    repaint();
}

void LayerCard::resized()
{
    if (phone)
    {
        // rules.md "Phones and tablets": a narrow card, everything stacked and sized for fingers
        k = pk;
        auto s = [this] (float v) { return juce::roundToInt (v * pk); };
        auto b = getLocalBounds().reduced (s (12), s (10));
        nameArea = b.removeFromTop (s (22)).toFloat();
        b.removeFromTop (s (4));
        auto row = b.removeFromTop (s (36));
        onSwitch.setBounds (row.removeFromRight (s (56)));
        row.removeFromRight (s (6));
        lock.setBounds (row.removeFromRight (s (40)));
        b.removeFromTop (s (6));
        sound.setBounds (b.removeFromTop (s (36)));
        b.removeFromTop (s (6));
        auto bottom = b.removeFromBottom (s (36));
        if (layer == sub::arpLayer)
        {
            speed.setBounds (bottom.removeFromLeft ((bottom.getWidth() - s (6)) / 2));
            bottom.removeFromLeft (s (6));
        }
        fineTune.setBounds (bottom);
        b.removeFromBottom (s (6));
        levelLabel.setBounds (b.removeFromTop (s (16)));
        levelLabel.setFont (theme::font (13.0f * pk));
        level.setBounds (b.removeFromTop (s (30)));
        b.removeFromTop (s (4));
        const int labelH = s (15);
        blendLabel.setFont (theme::font (12.5f * pk));
        toneLabel.setFont (theme::font (12.5f * pk));
        const int knobSize = juce::jlimit (16, s (64), juce::jmin (b.getHeight() - labelH, b.getWidth() / 2 - s (6)));
        const int groupY = b.getY() + (b.getHeight() - knobSize - labelH) / 2;
        const int cellW = b.getWidth() / 2;
        for (auto [knob, label, i] : { std::tuple { &blend, &blendLabel, 0 }, std::tuple { &tone, &toneLabel, 1 } })
        {
            const int x = b.getX() + i * cellW;
            knob->setBounds (x + (cellW - knobSize) / 2, groupY, knobSize, knobSize);
            label->setBounds (x, groupY + knobSize, cellW, labelH);
        }
        return;
    }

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

void LayerCard::refreshSoundMenu()
{
    const auto on = proc.instrumentsOn();
    std::vector<int> wanted;
    for (int i = 0; i < sub::numPresets (layer); ++i)
    {
        const int instrument = sub::instrumentOf (layer, i);   // -1: Blank Synth
        if (i == soundNow || instrument < 0 || sub::isOn (on, instrument)) wanted.push_back (i);
    }
    if (wanted != menuPresets)
    {
        menuPresets = wanted;
        sound.clear (juce::dontSendNotification);
        for (int i : menuPresets) sound.addItem (sub::preset (layer, i).name, i + 1);
    }
    sound.setSelectedId (soundNow + 1, juce::dontSendNotification);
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
    g.drawFittedText ("Every knob starts in the middle: the sound as the preset made it.",
                      head.translated (0.0f, 22.0f).withRight ((float) reset.getX() - 8.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.9f);
}

void FineTunePanel::setPhone (bool shouldBePhone, float pointScale)
{
    if (phone == shouldBePhone && pk == pointScale) return;
    phone = shouldBePhone;
    pk = pointScale;
    resized();
}

void FineTunePanel::resized()
{
    if (phone)
    {
        // two rows of five: the nine knobs, then the octave
        auto s = [this] (float v) { return juce::roundToInt (v * pk); };
        auto b = getLocalBounds().reduced (s (18), s (12));
        auto head = b.removeFromTop (s (44));
        done.setBounds (head.removeFromRight (s (90)).withSizeKeepingCentre (s (90), s (38)));
        head.removeFromRight (s (8));
        reset.setBounds (head.removeFromRight (s (170)).withSizeKeepingCentre (s (170), s (38)));
        b.removeFromTop (s (4));
        const int cols = 5, rowH = b.getHeight() / 2, cellW = b.getWidth() / cols;
        const int labelH = s (20);
        const int knobSize = juce::jmin (cellW - s (12), rowH - labelH - s (4));
        for (int i = 0; i <= numKnobs; ++i)
        {
            const auto cell = juce::Rectangle<int> (b.getX() + (i % cols) * cellW, b.getY() + (i / cols) * rowH, cellW, rowH);
            const int top = cell.getY() + (rowH - knobSize - labelH) / 2;
            if (i < numKnobs)
            {
                knobs[i].setBounds (cell.getX() + (cellW - knobSize) / 2, top, knobSize, knobSize);
                labels[i].setBounds (cell.getX(), top + knobSize, cellW, labelH);
            }
            else
            {
                const int h = std::max (36, s (40));
                octave.setBounds (cell.withSizeKeepingCentre (juce::jmin (cellW - s (4), s (124)), h).withY (top + (knobSize - h) / 2));
                octaveLabel.setBounds (cell.getX(), top + knobSize, cellW, labelH);
            }
        }
        return;
    }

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
// The instrument panel (rules.md "More strings and an instrument panel")

namespace
{
// "the Chords and the Arpeggio"
juce::String layerList (const bool* which)
{
    juce::StringArray names;
    for (int l = 0; l < sub::numLayers; ++l)
        if (which[l]) names.add ("the " + juce::String (sub::layerName (l)));
    if (names.size() <= 1) return names.joinIntoString ("");
    return names.joinIntoString (", ", 0, names.size() - 1) + " and " + names[names.size() - 1];
}

// The dots: a ring for each layer that can play it, filled for the one
// playing it now (paler while that layer is switched off).
void drawLayerDots (juce::Graphics& g, juce::Rectangle<float> area, const bool* canPlay, const bool* playing,
                    const bool* layerOn, float k, bool dimmed)
{
    const float d = 8.0f * k, step = area.getWidth() / (float) sub::numLayers;
    for (int l = 0; l < sub::numLayers; ++l)
    {
        const auto c = juce::Point<float> (area.getX() + step * ((float) l + 0.5f), area.getCentreY());
        auto colour = theme::layerColour (l);
        if (dimmed) colour = colour.withMultipliedAlpha (0.45f);
        if (playing[l])
        {
            const float a = layerOn[l] ? 1.0f : 0.45f;
            g.setColour (colour.withMultipliedAlpha (0.22f * a));
            g.fillEllipse (juce::Rectangle<float> (d * 2.0f, d * 2.0f).withCentre (c));
            g.setColour (colour.withMultipliedAlpha (a));
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (c));
        }
        else if (canPlay[l])
        {
            g.setColour (colour.withMultipliedAlpha (0.75f));
            g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (c).reduced (0.6f * k), 1.3f * k);
        }
        else
        {
            g.setColour (theme::edge);
            g.fillEllipse (juce::Rectangle<float> (2.5f * k, 2.5f * k).withCentre (c));
        }
    }
}
} // namespace

InstrumentPanel::Row::Row (int i) : instrument (i)
{
    addAndMakeVisible (toggle);
    toggle.addMouseListener (this, false);   // the row's highlight follows the mouse onto the switch and off it
}

void InstrumentPanel::Row::paint (juce::Graphics& g)
{
    const bool on = toggle.getToggleState();
    auto b = getLocalBounds().toFloat();
    if (isMouseOver (true))
    {
        g.setColour (theme::panelHi.withAlpha (0.7f));
        g.fillRoundedRectangle (b, 6.0f * k);
    }
    b.removeFromRight ((float) toggle.getWidth() + 10.0f * k);
    const auto dots = b.removeFromRight (56.0f * k);
    drawLayerDots (g, dots, canPlay, playing, layerOn, k, ! on);
    g.setColour (on ? theme::text : theme::faint);
    g.setFont (theme::font (15.0f * k));
    g.drawFittedText (sub::instrumentName (instrument), b.withTrimmedLeft (8.0f * k).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.85f);
}

void InstrumentPanel::Row::resized()
{
    if (minRowHeight > 0)
        toggle.setBounds (getLocalBounds().removeFromRight (juce::roundToInt (56.0f * k)));
    else
        toggle.setBounds (getLocalBounds().removeFromRight (juce::roundToInt (40.0f * k)).reduced (0, juce::roundToInt (3.0f * k)));
}

InstrumentPanel::InstrumentPanel (SublyteProcessor& p) : proc (p)
{
    done.onClick = [this] { if (onClose) onClose(); };
    setHelp (done, "Close the instrument list.");
    addAndMakeVisible (done);

    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    for (int i = 0; i < sub::numInstruments(); ++i)
    {
        const int group = (int) sub::instrumentGroup (i);
        if (std::find (headingGroup.begin(), headingGroup.end(), group) == headingGroup.end())
        {
            headingGroup.push_back (group);
            auto label = std::make_unique<juce::Label>();
            styleLabel (*label, sub::groupName ((sub::InstrumentGroup) group), theme::accent);
            list.addAndMakeVisible (*label);
            headings.push_back (std::move (label));
        }
        auto row = std::make_unique<Row> (i);
        for (int l = 0; l < sub::numLayers; ++l) row->canPlay[l] = sub::presetOf (l, i) >= 0;
        auto* r = row.get();
        r->toggle.onClick = [this, r]
        {
            const int refused = proc.setInstrumentOn (r->instrument, r->toggle.getToggleState());
            if (refused >= 0 && onMessage)
                onMessage (juce::String (sub::instrumentName (r->instrument)) + " stays on: it is the last instrument on for the "
                           + juce::String (sub::layerName (refused)) + ". Turn another one on first.");
            refresh();   // the switch shows what is on (a refused one goes back on)
        };
        list.addAndMakeVisible (*r);
        rows.push_back (std::move (row));
    }
    // the instrument table lists each group's instruments together
    std::sort (rows.begin(), rows.end(), [] (const auto& a, const auto& b)
               { return (int) sub::instrumentGroup (a->instrument) < (int) sub::instrumentGroup (b->instrument)
                        || ((int) sub::instrumentGroup (a->instrument) == (int) sub::instrumentGroup (b->instrument) && a->instrument < b->instrument); });
    refresh();
}

InstrumentPanel::Row* InstrumentPanel::rowFor (int instrument)
{
    for (auto& r : rows)
        if (r->instrument == instrument) return r.get();
    return nullptr;
}

void InstrumentPanel::refresh()
{
    const auto on = proc.instrumentsOn();
    int playing[sub::numLayers];
    bool layerOn[sub::numLayers];
    for (int l = 0; l < sub::numLayers; ++l)
    {
        playing[l] = sub::instrumentOf (l, (int) std::lround (proc.apvts.getRawParameterValue (ids::layerParam (l, "sound"))->load()));
        layerOn[l] = proc.apvts.getRawParameterValue (ids::layerParam (l, "on"))->load() > 0.5f;
    }
    for (auto& r : rows)
    {
        bool changed = r->toggle.getToggleState() != sub::isOn (on, r->instrument);
        r->toggle.setToggleState (sub::isOn (on, r->instrument), juce::dontSendNotification);
        bool playingHere[sub::numLayers];
        for (int l = 0; l < sub::numLayers; ++l)
        {
            playingHere[l] = playing[l] == r->instrument;
            changed = changed || r->playing[l] != playingHere[l] || r->layerOn[l] != layerOn[l];
            r->playing[l] = playingHere[l];
            r->layerOn[l] = layerOn[l];
        }
        if (! changed && r->getProperties().contains ("help")) continue;
        juce::String text = juce::String (sub::instrumentName (r->instrument)) + ", on " + layerList (r->canPlay) + ".";
        if (const auto now = layerList (r->playing); now.isNotEmpty())
            text << " Playing now on " << now << ".";
        text << (r->toggle.getToggleState() ? " Turn it off and the dice skip it and the menus leave it out."
                                            : " Off: the dice skip it and the menus leave it out.");
        setHelp (*r, text);
        r->repaint();
    }
}

void InstrumentPanel::setScale (float s, int minRows)
{
    k = s;
    minRowHeight = minRows;
    for (auto& r : rows)
    {
        r->k = s;
        r->minRowHeight = minRows;
    }
    resized();
}

void InstrumentPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (5.0f);
    // a soft shadow on the side it slid out from
    for (int i = 1; i <= 4; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.07f));
        g.fillRoundedRectangle (b.withTrimmedRight ((float) -i * 2.0f).translated ((float) -i, 0.0f), 14.0f);
    }
    g.setColour (theme::panel);
    g.fillRoundedRectangle (b, 14.0f);
    g.setColour (theme::accent.withAlpha (0.55f));
    g.drawRoundedRectangle (b, 14.0f, 1.4f);

    auto head = b.reduced (18.0f * k, 12.0f * k);
    g.setColour (theme::text);
    g.setFont (theme::font (19.0f * k, true));
    g.drawText ("Instruments", head.removeFromTop (30.0f * k), juce::Justification::centredLeft);
    g.setColour (theme::dim);
    g.setFont (theme::font (13.5f * k));
    g.drawText (juce::String ("Off: the dice skip it and the menus leave it out. Kept on this ")
                    + (touch::screenIsTouch() ? "device." : "computer."),
                head.removeFromTop (20.0f * k), juce::Justification::centredLeft);

    // what the dots mean, in the layers' own colours
    auto legend = legendArea;
    g.setFont (theme::font (13.0f * k));
    for (int l = 0; l < sub::numLayers; ++l)
    {
        const float d = 8.0f * k;
        g.setColour (theme::layerColour (l));
        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ legend.getX() + d * 0.5f, legend.getCentreY() }));
        legend.removeFromLeft (d + 5.0f * k);
        const juce::String name = sub::layerName (l);
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 2.0f;
        g.setColour (theme::dim);
        g.drawText (name, legend.removeFromLeft (w), juce::Justification::centredLeft);
        legend.removeFromLeft (12.0f * k);
    }
    g.setColour (theme::faint);
    g.drawText ("ring: can play it    lit: playing now", legend, juce::Justification::centredRight);
}

void InstrumentPanel::resized()
{
    auto s = [this] (float v) { return juce::roundToInt (v * k); };
    auto b = getLocalBounds().reduced (5).reduced (s (18), s (12));
    auto head = b.removeFromTop (s (30));
    done.setBounds (head.removeFromRight (s (80)).withSizeKeepingCentre (s (80), s (28)));
    b.removeFromTop (s (20));   // the line under the title
    legendArea = b.removeFromTop (s (24)).toFloat();
    b.removeFromTop (s (6));
    viewport.setBounds (b);

    // Two columns, the groups taking turns: the bowed and plucked strings side
    // by side at the top, keys and synth sounds under them.
    const int rowH = std::max (s (23), minRowHeight), headH = s (27), gap = s (22);
    int height[2] = { 0, 0 };
    for (size_t h = 0; h < headingGroup.size(); ++h)
    {
        int n = 0;
        for (auto& r : rows) n += (int) sub::instrumentGroup (r->instrument) == headingGroup[h] ? 1 : 0;
        height[h % 2] += headH + n * rowH;
    }
    const int tallest = std::max (height[0], height[1]);
    const bool scrolls = tallest > viewport.getHeight();   // more instruments than fit: it scrolls
    const int width = viewport.getWidth() - (scrolls ? viewport.getScrollBarThickness() : 0);
    const int colW = (width - gap) / 2;
    list.setSize (width, tallest);
    int y[2] = { 0, 0 };
    for (size_t h = 0; h < headingGroup.size(); ++h)
    {
        const int col = (int) (h % 2);
        const int x = col * (colW + gap);
        headings[h]->setBounds (x, y[col], colW, headH);
        headings[h]->setFont (theme::font (14.0f * k, true));
        headings[h]->setBorderSize ({ s (6), s (8), 0, 0 });
        y[col] += headH;
        for (auto& r : rows)
            if ((int) sub::instrumentGroup (r->instrument) == headingGroup[h])
            {
                r->setBounds (x, y[col], colW, rowH);
                y[col] += rowH;
            }
    }
}

// ---------------------------------------------------------------------------
SublyteEditor::SublyteEditor (SublyteProcessor& p)
    : AudioProcessorEditor (p), proc (p), fineTune (p), instrumentPanel (p)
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
        const juce::String about =
            "A calm loop synth for jamming.\n\n"
            "Recordings, all public domain (CC0):\n"
            "VSCO 2 Community Edition by Versilian Studios, recorded by Sam Gossner and "
            "Simon Dalzell, sample cutting by Elan Hickler (Soundemote). github.com/sgossner/VSCO-2-CE\n"
            "The Versilian Community Sample Library (dan tranh, bowed psaltery). github.com/sgossner/VCSL\n"
            "From the sfzinstruments collection: the Karoryfer x bigcat cello, played by Kamila "
            "Borowiak; the Aliexpress erhu; Cithara Barbarica; the Hungarian zither. github.com/sfzinstruments\n\n"
            "Built with JUCE. Licence: AGPLv3.\n\n" + SampleBank::report();
       #if JUCE_IOS || JUCE_ANDROID
        // rules.md "Phones and tablets": the phone's own message box, which scrolls
        juce::NativeMessageBox::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::InfoIcon, "Sublyte", about),
                                           nullptr);
       #else
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Sublyte", about);
       #endif
    };
    setHelp (infoButton, "About Sublyte, and the musicians whose recordings it plays.");
    addAndMakeVisible (infoButton);

    instrumentsButton.setClickingTogglesState (false);
    instrumentsButton.onClick = [this] { showInstruments (! instrumentsOpen); };
    setHelp (instrumentsButton, "Instruments: choose which ones the dice can roll and the menus offer.");
    addAndMakeVisible (instrumentsButton);

    for (int i = 0; i < sub::maxChords; ++i)
    {
        cards[i].index = i;
        cards[i].onClick = [this] (int idx) { showChordMenu (idx); };
        setHelp (cards[i], juce::String (touch::screenIsTouch() ? "Tap" : "Click") + " a chord to swap it for another one in this key.");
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
    instrumentPanel.onClose = [this] { showInstruments (false); };
    instrumentPanel.onMessage = [this] (const juce::String& text) { showHelp (text, true); };
    addChildComponent (instrumentPanel);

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

    styleLabel (help, defaultHelp(), theme::dim);
    help.setFont (theme::font (15.0f));
    addAndMakeVisible (help);

    // rules.md "Phones and tablets": the pages' names, at the top of the phone layout
    const char* pageName[numPages] = { "Loop", "Layers", "Mix" };
    const char* pageHelp[numPages] = { "The loop: the moods, the chords, Roll and Back. Swipe sideways for the other pages.",
                                       "The four layers: their sounds, volumes and quick knobs.",
                                       "Brightness, softness, motion and density for every layer, and the space and volume." };
    for (int i = 0; i < numPages; ++i)
    {
        pageButtons[i].setButtonText (pageName[i]);
        pageButtons[i].onClick = [this, i] { showPage (i); };
        setHelp (pageButtons[i], pageHelp[i]);
        addChildComponent (pageButtons[i]);
    }

    addMouseListener (&allMouse, true);   // never (this, true): see AllMouse

   #if JUCE_IOS || JUCE_ANDROID
    // the screen decides the size, held sideways; never set size limits, which
    // cut a phone's screen off (the iOS plugin: the host app may resize it)
    setResizable (true, false);
    int w = 1000, h = 640;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto r = display->userBounds;
        w = juce::roundToInt (std::max (r.getWidth(), r.getHeight()));
        h = juce::roundToInt (std::min (r.getWidth(), r.getHeight()));
    }
    setSize (w, h);
   #else
    setResizable (true, true);
    setResizeLimits (860, 550, 1600, 1024);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (1000.0 / 640.0);
    setSize (1000, 640);
   #endif
    if (touch::screenIsTouch()) showHelp (defaultHelp(), true);
    timerCallback();
    startTimerHz (30);
}

SublyteEditor::~SublyteEditor()
{
    removeMouseListener (&allMouse);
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

void SublyteEditor::showInstruments (bool show, bool slide)
{
    instrumentsOpen = show;
    instrumentsButton.setToggleState (show, juce::dontSendNotification);
    if (show)
    {
        instrumentPanel.refresh();
        instrumentPanel.toFront (false);
    }
    if (! slide) instrumentsOut = show ? 1.0f : 0.0f;
    placeInstrumentPanel();
}

void SublyteEditor::placeInstrumentPanel()
{
    // eased, so it slows as it arrives
    const float t = 1.0f - (1.0f - instrumentsOut) * (1.0f - instrumentsOut);
    const int hiddenBy = juce::roundToInt ((1.0f - t) * (float) (getWidth() - instrumentsArea.getX()));
    instrumentPanel.setBounds (instrumentsArea.translated (hiddenBy, 0));
    instrumentPanel.setVisible (instrumentsOut > 0.0f);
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
    auto shown = juce::PopupMenu::Options().withTargetComponent (&cards[index]);
    if (phone) shown = shown.withStandardItemHeight (juce::roundToInt (34.0f * pk));
    menu.showMenuAsync (shown,
                        [this, index, options] (int result)
                        {
                            if (result > 0 && result <= (int) options.size())
                                proc.setChord (index, options[(size_t) result - 1]);
                        });
}

void SublyteEditor::pointerEntered (const juce::MouseEvent& e)
{
    if (proc.learningTarget().isNotEmpty()) return;   // the line says what to do while learning
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("help"))
        {
            auto text = c->getProperties()["help"].toString();
            if (const auto assigned = proc.midiAssignment (learnTargetOf (c)); assigned.isNotEmpty())
                text << "  MIDI: " << assigned << ".";
            showHelp (text, true);
            return;
        }
}

void SublyteEditor::pointerExited (const juce::MouseEvent&)
{
    // on a touch screen the touched control's help stays a few seconds (timerCallback)
    if (! touch::screenIsTouch() && proc.learningTarget().isEmpty()) help.setText (defaultHelp(), juce::dontSendNotification);
}

// ---------------------------------------------------------------------------
// rules.md "MIDI control": right-click a control, then move a knob or press a pad

void SublyteEditor::pointerDown (const juce::MouseEvent& e)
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

void SublyteEditor::pointerUp (const juce::MouseEvent& e)
{
    // rules.md "Phones and tablets": a sideways swipe changes the page, except on
    // a knob or a slider, which it turns
    if (! phone || fineTune.isVisible() || instrumentsOpen || e.eventComponent == nullptr) return;
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (dynamic_cast<juce::Slider*> (c) != nullptr) return;
    const int dx = e.getDistanceFromDragStartX(), dy = e.getDistanceFromDragStartY();
    if (std::abs (dx) < juce::roundToInt (48.0f * pk) || std::abs (dx) < 2 * std::abs (dy)) return;
    showPage (juce::jlimit (0, numPages - 1, page + (dx < 0 ? 1 : -1)));
}

void SublyteEditor::showLearnMenuFor (juce::Component& control)
{
    if (const auto target = learnTargetOf (&control); target.isNotEmpty()) showLearnMenu (control, target);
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
    lastLearnMenu = target;
    const auto assigned = proc.midiAssignment (target);
    const bool learning = proc.learningTarget() == target;
    juce::PopupMenu menu;
    menu.addSectionHeader (targetName (target) + ": " + (assigned.isNotEmpty() ? assigned : juce::String ("no MIDI control")));
    menu.addItem (1, learning ? "Stop learning" : (assigned.isNotEmpty() ? "Learn another MIDI control" : "Learn MIDI"));
    if (assigned.isNotEmpty()) menu.addItem (2, "Forget " + assigned);
    juce::Component::SafePointer<juce::Component> safeControl (&control);
    auto options = juce::PopupMenu::Options().withTargetComponent (&control);
    if (phone) options = options.withStandardItemHeight (juce::roundToInt (34.0f * pk));
    menu.showMenuAsync (options,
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
                                showHelp ("Forgotten: " + targetName (target) + " has no MIDI control now.", true);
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
                          + (touch::screenIsTouch() ? " Press and hold it again to stop." : " Right-click it again to stop."),
                      juce::dontSendNotification);
    }
    else if (lastLearning.isNotEmpty())
    {
        const auto assigned = proc.midiAssignment (lastLearning);
        showHelp (assigned.isNotEmpty() ? targetName (lastLearning) + " now follows " + assigned + "."
                                        : (phone ? phoneNotes : defaultHelp()),
                  true);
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

    // rules.md "Phones and tablets": the help line rests on the notes of the
    // scale; a touched control's help stays a few seconds; the pages slide
    const bool helpExpired = helpHold > 0 && --helpHold == 0;
    if (phone)
    {
        phoneNotes = scaleNotes.getText();
        if (helpHold == 0 && proc.learningTarget().isEmpty() && help.getText() != phoneNotes)
            help.setText (phoneNotes, juce::dontSendNotification);
        if (pageShown != (float) page)
        {
            pageShown += ((float) page - pageShown) * 0.4f;   // eased, so it slows as it arrives
            if (std::abs (pageShown - (float) page) < 0.01f) pageShown = (float) page;
            placePages();
        }
    }
    else if (helpExpired && proc.learningTarget().isEmpty())
    {
        help.setText (defaultHelp(), juce::dontSendNotification);
    }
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

    // the instruments: the menus follow the list (this Sublyte's or another's)
    if (const int v = proc.instrumentsVersion(); v != lastInstrumentsVersion)
    {
        lastInstrumentsVersion = v;
        for (auto& card : layerCards) card->refreshSoundMenu();
    }
    if (const float target = instrumentsOpen ? 1.0f : 0.0f; instrumentsOut != target)
    {
        instrumentsOut = instrumentsOpen ? juce::jmin (1.0f, instrumentsOut + 0.2f) : juce::jmax (0.0f, instrumentsOut - 0.2f);
        placeInstrumentPanel();
    }
    if (instrumentPanel.isVisible()) instrumentPanel.refresh();
}

void SublyteEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (theme::bgTop, 0.0f, 0.0f, theme::bgBottom, 0.0f, b.getHeight(), false));
    g.fillAll();

    // a soft moon glow behind the loop
    const auto glowCentre = cardArea.translated (pageShift (loopPage), 0).toFloat().getCentre();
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

    if (phone) return;   // no room for the title on a phone's header
    g.setColour (theme::text);
    g.setFont (theme::font (30.0f * scale).withExtraKerningFactor (0.12f));
    g.drawText ("sublyte", juce::Rectangle<float> ((float) contentArea.getX() + 22.0f * scale, (float) contentArea.getY() + 14.0f * scale,
                                                   200.0f * scale, 44.0f * scale),
                juce::Justification::centredLeft);
}

void SublyteEditor::layoutCards (juce::Rectangle<int> area)
{
    area = area.translated (pageShift (loopPage), 0);
    const int n = juce::jmax (1, proc.currentLoop().numChords);
    const int w = juce::jmin (180, area.getWidth() / n);
    auto row = area.withSizeKeepingCentre (w * n, area.getHeight());
    for (int i = 0; i < n; ++i) cards[i].setBounds (row.removeFromLeft (w));
}

void SublyteEditor::showHelp (const juce::String& text, bool hold)
{
    help.setText (text, juce::dontSendNotification);
    // a touch screen has no hovering: what a touch showed stays a few seconds
    if (hold && touch::screenIsTouch()) helpHold = 30 * 4;
}

// ---------------------------------------------------------------------------
// rules.md "Phones and tablets": the phone layout's pages

int SublyteEditor::pageShift (int forPage) const
{
    return phone ? juce::roundToInt (((float) forPage - pageShown) * (float) getWidth()) : 0;
}

void SublyteEditor::showPage (int newPage, bool slide)
{
    page = juce::jlimit (0, numPages - 1, newPage);
    if (! slide) pageShown = (float) page;
    // the page names close Fine-tune and Instruments, which cover the page
    fineTune.setVisible (false);
    if (instrumentsOpen) showInstruments (false, slide);
    for (int i = 0; i < numPages; ++i) pageButtons[i].setToggleState (i == page, juce::dontSendNotification);
    placePages();
}

void SublyteEditor::placePages()
{
    if (! phone) return;
    for (auto& p : placed) p.c->setBounds (p.home.translated (pageShift (p.page), 0));
    layoutCards (cardArea);
    repaint();
}

void SublyteEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0) return;
    // The desktop window, fitted inside, wherever it fits at its smallest size
    // (860 by 550) or bigger; the phone layout everywhere else.
    scale = juce::jmin ((float) getWidth() / 1000.0f, (float) getHeight() / 640.0f);
    phone = scale < 0.855f;
    for (auto& b : pageButtons) b.setVisible (phone);
    scaleNotes.setVisible (! phone);
    scaleLabel.setVisible (! phone);
    for (auto& card : layerCards) card->setPhone (phone, pk);
    if (phone)
    {
        layoutPhone();
    }
    else
    {
        placed.clear();
        if (helpHold == 0 && proc.learningTarget().isEmpty()) help.setText (defaultHelp(), juce::dontSendNotification);
        layoutDesktop();
    }
}

void SublyteEditor::layoutPhone()
{
    pk = juce::jlimit (0.85f, 1.3f, (float) getHeight() / 390.0f);
    auto p = [this] (float v) { return juce::roundToInt (v * pk); };
    placed.clear();
    auto put = [this] (juce::Component& c, juce::Rectangle<int> r, int onPage) { placed.push_back ({ &c, r, onPage }); };
    auto area = getLocalBounds().reduced (p (8));

    // the header, on every page: play and tempo | the pages | key, Instruments, About
    auto header = area.removeFromTop (p (46));
    const int buttonH = p (40);
    auto transport = header.removeFromLeft (header.getHeight() + p (6) + p (150));
    dawLabel.setBounds (transport);
    playButton.setBounds (transport.removeFromLeft (header.getHeight()));
    transport.removeFromLeft (p (6));
    tempo.setBounds (transport.withSizeKeepingCentre (transport.getWidth(), p (32)));
    infoButton.setBounds (header.removeFromRight (p (40)).withSizeKeepingCentre (p (40), buttonH));
    header.removeFromRight (p (6));
    instrumentsButton.setBounds (header.removeFromRight (p (112)).withSizeKeepingCentre (p (112), buttonH));
    header.removeFromRight (p (8));
    keyBox.setBounds (header.removeFromRight (p (80)).withSizeKeepingCentre (p (80), buttonH));
    header.removeFromRight (p (8));
    header = header.withTrimmedLeft (p (8));
    const int tabW = juce::jmin (p (82), header.getWidth() / numPages);
    auto tabs = header.withSizeKeepingCentre (tabW * numPages, buttonH);
    for (auto& b : pageButtons) b.setBounds (tabs.removeFromLeft (tabW).reduced (p (2), 0));
    for (int i = 0; i < numPages; ++i) pageButtons[i].setToggleState (i == page, juce::dontSendNotification);

    // the help line, on every page: the notes of the scale, or what a touch asked about
    help.setBounds (area.removeFromBottom (p (24)));
    help.setFont (theme::font (14.0f * pk));
    area.removeFromBottom (p (4));
    area.removeFromTop (p (6));
    pageArea = area;

    // Loop: the moods, the chords, then [lock] (Roll) [Back], then - count + | bars | variation
    {
        auto a = area;
        auto moodRow = a.removeFromTop (p (40));
        const int moodW = moodRow.getWidth() / sub::numMoods;
        auto moods = moodRow.withSizeKeepingCentre (moodW * sub::numMoods, moodRow.getHeight());
        for (auto& m : moodButtons) put (m, moods.removeFromLeft (moodW).reduced (p (2), 0), loopPage);
        a.removeFromTop (p (6));
        auto rowB = a.removeFromBottom (p (42));
        a.removeFromBottom (p (4));
        auto rowA = a.removeFromBottom (p (48));
        a.removeFromBottom (p (6));
        cardArea = a;

        auto centre = rowA.withSizeKeepingCentre (p (42 + 10 + 180 + 10 + 84), rowA.getHeight());
        put (chordLock, centre.removeFromLeft (p (42)).withSizeKeepingCentre (p (42), p (42)), loopPage);
        centre.removeFromLeft (p (10));
        put (dice, centre.removeFromLeft (p (180)), loopPage);
        centre.removeFromLeft (p (10));
        put (backButton, centre.withSizeKeepingCentre (p (84), p (42)), loopPage);

        put (fewer, rowB.removeFromLeft (p (42)), loopPage);
        put (countLabel, rowB.removeFromLeft (p (84)), loopPage);
        put (more, rowB.removeFromLeft (p (42)), loopPage);
        rowB.removeFromLeft (p (12));
        put (barsLabel, rowB.removeFromLeft (p (70)), loopPage);
        rowB.removeFromLeft (p (4));
        for (auto& b : barButtons) put (b, rowB.removeFromLeft (p (46)).reduced (p (2), 0), loopPage);
        rowB.removeFromLeft (p (12));
        put (variationLabel, rowB.removeFromLeft (p (76)), loopPage);
        put (variation, rowB, loopPage);
    }

    // Layers: the four cards side by side
    {
        const int lw = area.getWidth() / sub::numLayers;
        for (int l = 0; l < sub::numLayers; ++l)
        {
            layerCards[l]->setPhone (true, pk);
            put (*layerCards[l], area.withX (area.getX() + l * lw).withWidth (lw), layersPage);
        }
    }

    // Mix: the mood knobs, then space, size and volume, each with its name
    {
        const auto a = area.reduced (p (8), 0);
        const int cells = numMoodKnobs + 3;
        const int cellW = a.getWidth() / cells;
        const int knob = juce::jmin (cellW - p (14), a.getHeight() - p (60), p (110));
        const int y = a.getY() + (a.getHeight() - knob - p (24)) / 2;
        int x = a.getX() + (a.getWidth() - cellW * cells) / 2;
        auto cell = [&] (juce::Slider& k, juce::Label& label)
        {
            put (k, { x + (cellW - knob) / 2, y, knob, knob }, mixPage);
            put (label, { x, y + knob + p (4), cellW, p (20) }, mixPage);
            x += cellW;
        };
        for (int i = 0; i < numMoodKnobs; ++i) cell (moodKnobs[i], moodKnobLabels[i]);
        cell (spaceKnob, spaceLabel);
        cell (sizeKnob, sizeLabel);
        cell (volumeKnob, volumeLabel);
    }

    // Fine-tune and Instruments cover the page, under the header
    fineTune.setPhone (true, pk);
    fineTune.setBounds (pageArea);
    instrumentPanel.setScale (juce::jlimit (1.0f, 1.5f, (float) pageArea.getWidth() / 500.0f), std::max (32, p (36)));
    instrumentsArea = pageArea;
    placeInstrumentPanel();
    placePages();
}

void SublyteEditor::layoutDesktop()
{
    // the window's design, 1000 by 640, fitted and centred (a tablet's screen
    // is not that shape; the desktop window always is)
    contentArea = juce::Rectangle<int> (juce::roundToInt (1000.0f * scale), juce::roundToInt (640.0f * scale))
                      .withCentre (getLocalBounds().getCentre());
    auto s = [this] (float v) { return juce::roundToInt (v * scale); };
    auto area = contentArea.reduced (s (20), s (14));
    help.setFont (theme::font (15.0f));

    // header: title (painted) | key + scale | transport | info
    auto header = area.removeFromTop (s (44));
    header.removeFromLeft (s (150));
    infoButton.setBounds (header.removeFromRight (s (32)).withSizeKeepingCentre (s (30), s (30)));
    header.removeFromRight (s (8));
    instrumentsButton.setBounds (header.removeFromRight (s (112)).withSizeKeepingCentre (s (112), s (32)));
    header.removeFromRight (s (14));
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
    const int panelTop = area.getY();   // the instrument panel's top edge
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
    fineTune.setPhone (false, 1.0f);
    fineTune.setBounds (layers);

    // the instrument panel: over the right side, from the moods down to the
    // footer, so the help line stays in view
    instrumentPanel.setScale (scale);
    const int panelW = juce::jmin (instrumentPanel.preferredWidth(), contentArea.getWidth() - s (40));
    instrumentsArea = juce::Rectangle<int> (contentArea.getRight() - s (12) - panelW, panelTop, panelW, footer.getY() - panelTop);
    placeInstrumentPanel();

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
