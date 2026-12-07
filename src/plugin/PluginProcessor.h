#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../engine/Engine.h"
#include "InstrumentChoices.h"
#include "MidiMap.h"

#include <array>
#include <atomic>
#include <vector>

class SublyteProcessor : public juce::AudioProcessor,
                         private juce::Timer,
                         private juce::AudioProcessorParameter::Listener
{
public:
    SublyteProcessor();
    ~SublyteProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Sublyte"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Sublyte"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // The loop: the mood, key and lengths are parameters; the chords and the
    // roll are saved with the project. Message thread writes, audio thread reads.
    sub::Loop currentLoop() const;
    void rollDiceWithSeed (uint32_t seed);   // the chords only (a new Sublyte's first loop)
    void setChord (int index, sub::Chord chord);

    // rules.md "More moods": clicking a mood also sets the tempo, Space and
    // Size to that mood's. (A DAW automating "mood" changes only the mood.)
    void applyMood (int moodIndex);

    // rules.md "The dice roll the sounds too". Message thread only.
    // A roll changes the chords and every unlocked layer's sound (which then
    // arrives as made: its fine-tune goes back to the middle). Back undoes rolls.
    // rules.md "MIDI control": while the loop plays, a roll or Back lands on the
    // next bar; stopped, at once. Another Roll while one waits replaces it;
    // Back while a roll waits cancels it.
    void rollDice();                         // a random roll
    void rollWithSeed (uint32_t seed);       // the same, for a given roll (tests)
    bool canGoBack() const { return ! history.empty() || waiting() == Waiting::roll; }
    void goBack();
    enum class Waiting { nothing, roll, back };
    Waiting waiting() const;                 // what is waiting for the next bar
    static constexpr int chordsLock = sub::numLayers;   // locks 0..3 are the layers' sounds
    bool isLocked (int what) const { return what >= 0 && what <= chordsLock && lockRaw[what]->load() > 0.5f; }
    void setLocked (int what, bool locked);
    static constexpr int maxHistory = 20;

    // rules.md "In a DAW": the DAW's play button and tempo drive the loop. The
    // standalone app (or a host that gives no position) uses Sublyte's own.
    bool isStandaloneApp() const { return wrapperType == wrapperType_Standalone; }
    bool hostControlsTransport() const { return hostTransport.load(); }
    void setPlaying (bool shouldPlay);
    bool isOwnTransportPlaying() const { return ownPlaying.load(); }

    const sub::EngineStatus& status() const { return engine.status; }

    // rules.md "MIDI control": MIDI learn. A target is a parameter id, or
    // "mood:<n>" for a mood button. Message thread only.
    bool isLearnable (const juce::String& target) const { return targetIndex (target) >= 0; }
    void startLearning (const juce::String& target);
    void stopLearning() { learnTarget = -1; }
    juce::String learningTarget() const;                       // empty when not learning
    juce::String midiAssignment (const juce::String& target) const;   // "CC 21, channel 1", or empty
    void forgetMidi (const juce::String& target);
    const juce::File& midiMapFile() const { return midiMap.getFile(); }

    // rules.md "More strings and an instrument panel": instruments on or off,
    // kept on this computer. Off: the dice never pick it, the layer menus hide
    // it, and a layer playing it changes at once to one that is on (even a
    // locked layer; it stays locked). Message thread only.
    bool isInstrumentOn (int instrument) const { return sub::isOn (instruments.mask(), instrument); }
    sub::InstrumentMask instrumentsOn() const { return instruments.mask(); }
    // Refused when it is the last instrument a layer has on: returns that
    // layer, and nothing changes. Otherwise -1.
    int setInstrumentOn (int instrument, bool on);
    int instrumentsVersion() const { return instrumentsChanged.load(); }   // changes whenever the list does
    const juce::File& instrumentsFile() const { return instruments.getFile(); }

    // Runs on the message thread (a timer). Everything a controller, a DAW or the
    // audio thread asked for that must happen there: rolls, Back, moods, learned
    // assignments, and making a roll that landed on its bar the saved state.
    // Tests call it directly.
    void handlePendingActions();

private:
    static uint8_t pack (sub::Chord c) { return (uint8_t) ((c.degree & 7) | ((uint8_t) c.shape << 4)); }
    static sub::Chord unpack (uint8_t v) { return { (uint8_t) (v & 7), (sub::Shape) std::min (v >> 4, (int) sub::Shape::count - 1) }; }
    void storeLoop (const sub::Loop& loop);
    float plain (const juce::String& id) const;
    void setPlain (const juce::String& id, float value);
    void timerCallback() override { handlePendingActions(); }
    void parameterValueChanged (int parameterIndex, float newValue) override;
    void parameterGestureChanged (int, bool) override {}

    // What a roll can change, so Back can put it back.
    struct Snapshot
    {
        std::array<uint8_t, sub::maxChords> chords {};
        uint32_t seed = 1;
        float sound[sub::numLayers] {}, octave[sub::numLayers] {};
        float knobs[sub::numLayers][9] {};
        // what it changes: bit l = layer l's sound, bit chordsLock = the chords.
        // A roll leaves out what is locked, so a locked layer's knobs moved
        // while the roll waits for its bar are kept; Back puts back everything.
        uint8_t touched = 0xff;
        bool touches (int what) const { return (touched >> what) & 1; }
    };
    Snapshot snapshot() const;
    void restore (const Snapshot&);

    // rules.md "More strings and an instrument panel"
    bool layerHasInstrumentOn (int layer, sub::InstrumentMask on) const;
    bool changeIfOff (Snapshot&, int layer, uint32_t seed) const;   // true if it changed the layer
    void moveOffInstruments (uint32_t seed);   // every layer, and a change waiting for its bar
    InstrumentChoices instruments;
    std::atomic<int> instrumentsChanged { 0 };

    // A roll or Back waiting for the next bar. The message thread fills
    // `pending` while `pendingState` is idle, then sets waitingForBar; the audio
    // thread moves it to inPlace at the bar and plays `pending` from that sample
    // on; the message thread then makes it the real state and sets idle.
    enum PendingState { idle, waitingForBar, inPlace };
    void schedule (const Snapshot& target, bool isBack, std::vector<Snapshot> popped);
    bool takeBackWaiting();     // true: it was waiting and now is not; false: nothing waits (one that just landed is committed)
    void cancelWaiting();       // and puts the history back as it was
    void commitIfInPlace();
    sub::EngineParams engineParams (const Snapshot* over) const;
    sub::Loop loopFrom (const Snapshot* over) const;
    Snapshot pending;
    bool pendingIsBack = false;
    std::vector<Snapshot> pendingPopped;   // history entries a waiting Back took
    std::atomic<int> pendingState { idle };
    std::atomic<bool> readingPending { false };   // the audio thread is copying `pending`
    std::atomic<uint32_t> blocksProcessed { 0 };
    uint32_t blocksAtLastTick = 0;
    int ticksWithoutAudio = 0, ticksSinceFileCheck = 0;

    sub::Engine engine;
    std::array<std::atomic<uint8_t>, sub::maxChords> chordSlots;
    std::atomic<uint32_t> seed { 1 };
    std::vector<Snapshot> history;

    std::atomic<bool> ownPlaying { false }, restartOwn { false }, hostTransport { false };
    double ownBeat = 0.0;
    double sampleRateCopy = 48000.0;

    std::array<sub::MidiNote, 512> midiScratch {};
    std::vector<float> scratchRight;

    // MIDI control (rules.md "MIDI control").
    enum class Kind { knob, toggle, trigger, mood };
    struct Target
    {
        juce::String id;
        Kind kind = Kind::knob;
        juce::RangedAudioParameter* param = nullptr;
        int mood = -1;
    };
    int targetIndex (const juce::String& id) const;
    void rebuildSourceTable();
    void press (const Target&);   // audio thread: a pad or button on a controller went down
    std::vector<Target> targets;                       // fixed after construction: the audio thread reads it
    std::array<std::atomic<int16_t>, midisource::count> sourceTable;   // source -> target index, -1 = none
    MidiMap midiMap;
    std::atomic<int> learnTarget { -1 }, learnedTarget { -1 }, learnedSource { -1 };
    std::array<uint8_t, 16 * 128> lastController {};   // audio thread: last CC values, for "went up past the middle"
    enum Request { requestRoll = 1, requestBack = 2, requestPlay = 4 };
    std::atomic<int> requests { 0 }, moodRequest { 0 };
    juce::RangedAudioParameter *rollParam = nullptr, *backParam = nullptr, *playParam = nullptr;
    std::atomic<bool> rollWasOn { false }, backWasOn { false }, playWasOn { false };

    struct LayerRaw
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* level = nullptr;
        std::atomic<float>* sound = nullptr;
        std::atomic<float>* knobs[9] {};
        std::atomic<float>* octave = nullptr;
    };
    LayerRaw layerRaw[sub::numLayers];
    std::atomic<float>* lockRaw[sub::numLayers + 1] {};
    std::atomic<float>*mood, *key, *chords, *bars, *tempo, *variation, *arpRate, *space, *spaceSize, *volume,
                       *brightness, *softness, *motion, *density;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SublyteProcessor)
};
