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
    // rules.md "Phones and tablets": a narrow card, everything stacked, sized for fingers
    void setPhone (bool phone, float pointScale);

    Learnable<juce::ToggleButton> onSwitch;
    Learnable<LockButton> lock;
    Learnable<juce::ComboBox> sound, speed;
    Learnable<juce::Slider> level;
    Learnable<juce::Slider> blend, tone;   // quick knobs: the same settings as on the fine-tune page
    Learnable<juce::TextButton> fineTune { "Fine-tune" };

private:
    SublyteProcessor& proc;
    int layer;
    float glow = 0.0f;
    float k = 1.0f;   // the card's size relative to its design size (232 px tall)
    bool phone = false;
    float pk = 1.0f;  // phone: the size of a point
    juce::Rectangle<float> nameArea;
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
    // minRowHeight: on a phone, rows (and their switches) at least this tall, for fingers
    void setScale (float s, int minRowHeight = 0);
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
        Learnable<juce::ToggleButton> toggle;   // on a touch screen, a drag (scrolling the list) does not flip it
        bool canPlay[sub::numLayers] {}, playing[sub::numLayers] {}, layerOn[sub::numLayers] {};
        float k = 1.0f;
        int minRowHeight = 0;
    };
    Row* rowFor (int instrument);   // tests: click its switch

private:
    SublyteProcessor& proc;
    float k = 1.0f;
    int minRowHeight = 0;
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
    // rules.md "Phones and tablets": the knobs in two rows, sized for fingers
    void setPhone (bool phone, float pointScale);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int numKnobs = 9;
    Learnable<juce::Slider> knobs[numKnobs];
    Learnable<juce::Slider> octave;

private:
    SublyteProcessor& proc;
    int layer = 0;
    juce::Label labels[numKnobs], octaveLabel;
    Learnable<juce::TextButton> reset { "Back to the preset" }, done { "Done" };
    bool phone = false;
    float pk = 1.0f;
    std::unique_ptr<SliderAttachment> attachments[numKnobs], octaveAttachment;
};

class SublyteEditor : public juce::AudioProcessorEditor, public LearnMenuHost, private juce::Timer
{
public:
    explicit SublyteEditor (SublyteProcessor&);
    ~SublyteEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    // The pointer over the editor and every control on it, each event once
    // (allMouse, below): the help line follows the pointer, a right-click
    // opens the MIDI menu, and on phones a sideways swipe changes the page.
    void pointerEntered (const juce::MouseEvent&);
    void pointerExited (const juce::MouseEvent&);
    void pointerDown (const juce::MouseEvent&);   // a right-click anywhere: the MIDI menu
    void pointerUp (const juce::MouseEvent&);     // phones: a sideways swipe changes the page
    void showLearnMenuFor (juce::Component& control) override;   // a long press on a touch screen

    // rules.md "Phones and tablets": where the desktop window does not fit, three
    // pages of controls sized for fingers, under a header and over a help line
    enum Page { loopPage, layersPage, mixPage, numPages };
    bool phoneLayout() const { return phone; }
    void showPage (int page, bool slide = true);
    int shownPage() const { return page; }
    juce::Rectangle<int> phonePageArea() const { return pageArea; }   // under the header, over the help line
    juce::String lastLearnMenuForTests() const { return lastLearnMenu; }

    // for the test host's snapshots
    void openFineTune (int layer);
    void refresh() { timerCallback(); }
    void closeFineTune() { fineTune.setVisible (false); }
    bool fineTuneShown() const { return fineTune.isVisible(); }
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
    Learnable<juce::ComboBox> keyBox;
    juce::Label scaleLabel, dawLabel;
    Learnable<PlayButton> playButton;
    Learnable<juce::Slider> tempo;
    Learnable<juce::TextButton> infoButton { "i" };
    Learnable<juce::TextButton> instrumentsButton { "Instruments" };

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
    juce::String lastLearnMenu;

    // Hands the pointer* functions every mouse event from the editor and its
    // controls. Not the editor listening to itself: JUCE then gives it its own
    // events twice, once as the component and once as a listener, and a swipe
    // that started between two controls turned two pages, skipping Layers.
    struct AllMouse final : juce::MouseListener
    {
        explicit AllMouse (SublyteEditor& e) : editor (e) {}
        void mouseEnter (const juce::MouseEvent& e) override { editor.pointerEntered (e); }
        void mouseExit (const juce::MouseEvent& e) override { editor.pointerExited (e); }
        void mouseDown (const juce::MouseEvent& e) override { editor.pointerDown (e); }
        void mouseUp (const juce::MouseEvent& e) override { editor.pointerUp (e); }
        SublyteEditor& editor;
    };
    AllMouse allMouse { *this };

    // the phone layout (rules.md "Phones and tablets")
    bool phone = false;
    float pk = 1.0f;                    // the size of a point on the phone layout
    int page = loopPage;
    float pageShown = 0.0f;             // slides towards page
    Learnable<juce::TextButton> pageButtons[numPages];
    juce::Rectangle<int> pageArea, contentArea;
    struct Placed { juce::Component* c; juce::Rectangle<int> home; int page; };
    std::vector<Placed> placed;         // each control on a page, where it sits when its page is shown
    int helpHold = 0;                   // timer ticks a touched control's help stays on the help line
    juce::String phoneNotes;            // the help line's resting text: the notes of the scale
    void layoutDesktop();
    void layoutPhone();
    void placePages();
    int pageShift (int forPage) const;
    void showHelp (const juce::String& text, bool hold);   // hold: keep it a few seconds (phones)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SublyteEditor)
};
