#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Learnable.h"
#include "PluginProcessor.h"
#include "Theme.h"

#include <functional>

using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

// One chord of the loop. Click to change it (rules.md "How a loop is made").
class ChordCard : public juce::Component
{
public:
    std::function<void (int)> onClick;
    int index = 0;

    // notes: the chord's notes, shown under its name. upcoming: the next chord,
    // glowing during the last beat before it arrives (rules.md "Help while jamming").
    void set (const juce::String& name, const juce::String& notes, bool active, float progress, bool upcoming);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

private:
    juce::String name, notes;
    bool active = false, upcoming = false;
    float progress = 0.0f;
};

// A padlock: locked = the dice keep this (rules.md "The dice roll the sounds too").
class LockButton : public juce::Button
{
public:
    LockButton() : juce::Button ("Lock") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class DiceButton : public juce::Button
{
public:
    DiceButton() : juce::Button ("Roll") {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class PlayButton : public juce::Button
{
public:
    PlayButton() : juce::Button ("Play") {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// A layer of the loop: on/off, sound, volume (rules.md "What plays in the loop").
class LayerCard : public juce::Component
{
public:
    LayerCard (SublyteProcessor&, int layer, std::function<void (int)> onFineTune);
    void paint (juce::Graphics&) override;
    void resized() override;
    // How loud the layer is right now (its peak); the dot glows with it.
    void setLevel (float peak);
    // rules.md "More strings and an instrument panel": the sound menu lists the
    // instruments that are on, Blank Synth, and the sound playing now.
    void refreshSoundMenu();
    std::vector<int> soundMenuPresets() const { return menuPresets; }   // what the menu lists (tests)

    Learnable<juce::ToggleButton> onSwitch;
    Learnable<LockButton> lock;
    juce::ComboBox sound, speed;
    Learnable<juce::Slider> level;
    Learnable<juce::Slider> blend, tone;   // quick knobs: the same settings as on the fine-tune page
    juce::TextButton fineTune { "Fine-tune" };

private:
    SublyteProcessor& proc;
    int layer;
    float glow = 0.0f;
    float k = 1.0f;   // the card's size relative to its design size (232 px tall)
    juce::Label levelLabel, blendLabel, toneLabel;
    std::unique_ptr<ButtonAttachment> onAttachment;
    // the sound menu leaves out instruments that are off, so its items are not
    // the parameter's choices one for one: bound by hand
    std::unique_ptr<juce::ParameterAttachment> soundBinding;
    int soundNow = 0;
    std::vector<int> menuPresets;
    std::unique_ptr<ComboAttachment> speedAttachment;
    std::unique_ptr<SliderAttachment> levelAttachment, blendAttachment, toneAttachment;
};

// rules.md "More strings and an instrument panel": every instrument with an on /
// off switch, grouped, with the layers that can play it (lit: playing now).
// Off: the dice skip it and the layer menus hide it. Slides out over the right
// side of the window.
class InstrumentPanel : public juce::Component
{
public:
    explicit InstrumentPanel (SublyteProcessor&);
    std::function<void()> onClose;
    std::function<void (const juce::String&)> onMessage;   // for the help line: why a switch stayed on
    void refresh();   // the switches and the lights follow the processor
    void setScale (float s);
    int preferredWidth() const { return juce::roundToInt (500.0f * k); }

    void paint (juce::Graphics&) override;
    void resized() override;

    // One instrument: its name, a dot for each layer, its switch.
    class Row : public juce::Component
    {
    public:
        explicit Row (int instrument);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        const int instrument;
        juce::ToggleButton toggle;
        bool canPlay[sub::numLayers] {}, playing[sub::numLayers] {}, layerOn[sub::numLayers] {};
        float k = 1.0f;
    };
    Row* rowFor (int instrument);   // tests: click its switch

private:
    SublyteProcessor& proc;
    float k = 1.0f;
    juce::TextButton done { "Done" };
    juce::Viewport viewport;
    juce::Component list;
    std::vector<std::unique_ptr<Row>> rows;
    std::vector<std::unique_ptr<juce::Label>> headings;   // one per group, in the list
    std::vector<int> headingGroup;
    juce::Rectangle<float> legendArea;
};

// The "build it from scratch" page for one layer: PLACEHOLDER controls
// (design.md #13). Every knob starts in the middle: the preset as made.
class FineTunePanel : public juce::Component
{
public:
    explicit FineTunePanel (SublyteProcessor&);
    void showLayer (int layer);
    int shownLayer() const { return layer; }
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int numKnobs = 9;
    Learnable<juce::Slider> knobs[numKnobs];
    Learnable<juce::Slider> octave;

private:
    SublyteProcessor& proc;
    int layer = 0;
    juce::Label labels[numKnobs], octaveLabel;
    juce::TextButton reset { "Back to the preset" }, done { "Done" };
    std::unique_ptr<SliderAttachment> attachments[numKnobs], octaveAttachment;
};

class SublyteEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SublyteEditor (SublyteProcessor&);
    ~SublyteEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;   // a right-click anywhere: the MIDI menu

    // for the test host's snapshots
    void openFineTune (int layer);
    void refresh() { timerCallback(); }
    void closeFineTune() { fineTune.setVisible (false); }
    void learnMidi (const juce::String& target);   // what "Learn MIDI" in a control's right-click menu does
    // the instrument panel: slides in and out; at once for the snapshots and tests
    void showInstruments (bool show, bool slide = true);
    bool instrumentsShown() const { return instrumentsOpen; }
    InstrumentPanel& instrumentPanelForTests() { return instrumentPanel; }
    LayerCard& layerCardForTests (int layer) { return *layerCards[layer]; }
    juce::String helpText() const { return help.getText(); }

private:
    void timerCallback() override;
    void showChordMenu (int index);
    void setParam (const juce::String& id, float plainValue);
    void layoutCards (juce::Rectangle<int> area);

    // rules.md "MIDI control": MIDI learn
    void showLearnMenu (juce::Component& control, const juce::String& target);
    void beginLearning (const juce::String& target, juce::Component* control);
    juce::String targetName (const juce::String& target) const;   // "Volume", "the Calm mood"
    void showLearningHelp();
    juce::Component::SafePointer<juce::Component> learningControl;   // glows while it learns
    juce::String lastLearning;
    float learnPulse = 0.0f;

    SublyteProcessor& proc;
    SublyteLookAndFeel lookAndFeel;
    float scale = 1.0f;

    // header
    juce::ComboBox keyBox;
    juce::Label scaleLabel, dawLabel;
    Learnable<PlayButton> playButton;
    Learnable<juce::Slider> tempo;
    juce::TextButton infoButton { "i" };
    juce::TextButton instrumentsButton { "Instruments" };

    // moods: a row of their own, under the header
    Learnable<juce::TextButton> moodButtons[sub::numMoods];

    // the loop
    ChordCard cards[sub::maxChords];
    juce::Rectangle<int> cardArea;
    Learnable<juce::TextButton> fewer { "-" }, more { "+" };
    juce::Label countLabel, barsLabel, variationLabel;
    Learnable<juce::TextButton> barButtons[3];
    Learnable<DiceButton> dice;          // lit while a roll waits for the next bar
    Learnable<LockButton> chordLock;
    Learnable<juce::TextButton> backButton { "Back" };   // lit while Back waits for the next bar
    Learnable<juce::Slider> variation;
    juce::Label scaleNotes;

    // layers
    std::unique_ptr<LayerCard> layerCards[sub::numLayers];
    FineTunePanel fineTune;

    // the instrument panel, over the right side of the window
    InstrumentPanel instrumentPanel;
    juce::Rectangle<int> instrumentsArea;   // where it sits when it is all the way out
    bool instrumentsOpen = false;
    float instrumentsOut = 0.0f;            // 0 = hidden, 1 = all the way out
    int lastInstrumentsVersion = -1;
    void placeInstrumentPanel();

    // footer: the mood knobs | help | space and volume
    static constexpr int numMoodKnobs = 4;
    Learnable<juce::Slider> moodKnobs[numMoodKnobs];
    juce::Label moodKnobLabels[numMoodKnobs];
    std::unique_ptr<SliderAttachment> moodKnobAttachments[numMoodKnobs];
    Learnable<juce::Slider> spaceKnob, sizeKnob, volumeKnob;
    juce::Label spaceLabel, sizeLabel, volumeLabel, help;

    std::unique_ptr<ComboAttachment> keyAttachment;
    std::unique_ptr<SliderAttachment> tempoAttachment, variationAttachment, spaceAttachment, sizeAttachment, volumeAttachment;

    int lastChordCount = -1;
    bool lastHostTransport = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SublyteEditor)
};
