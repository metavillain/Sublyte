#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../engine/Engine.h"

#include <array>
#include <atomic>

class SublyteProcessor : public juce::AudioProcessor
{
public:
    SublyteProcessor();
    ~SublyteProcessor() override = default;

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
    void rollDice();                         // a random roll
    void rollWithSeed (uint32_t seed);       // the same, for a given roll (tests)
    bool canGoBack() const { return ! history.empty(); }
    void goBack();
    static constexpr int chordsLock = sub::numLayers;   // locks 0..3 are the layers' sounds
    bool isLocked (int what) const { return what >= 0 && what <= chordsLock && locks[(size_t) what].load(); }
    void setLocked (int what, bool locked) { if (what >= 0 && what <= chordsLock) locks[(size_t) what] = locked; }
    static constexpr int maxHistory = 20;

    // rules.md "In a DAW": the DAW's play button and tempo drive the loop. The
    // standalone app (or a host that gives no position) uses Sublyte's own.
    bool isStandaloneApp() const { return wrapperType == wrapperType_Standalone; }
    bool hostControlsTransport() const { return hostTransport.load(); }
    void setPlaying (bool shouldPlay);
    bool isOwnTransportPlaying() const { return ownPlaying.load(); }

    const sub::EngineStatus& status() const { return engine.status; }

private:
    static uint8_t pack (sub::Chord c) { return (uint8_t) ((c.degree & 7) | ((uint8_t) c.shape << 4)); }
    static sub::Chord unpack (uint8_t v) { return { (uint8_t) (v & 7), (sub::Shape) std::min (v >> 4, (int) sub::Shape::count - 1) }; }
    void storeLoop (const sub::Loop& loop);
    float plain (const juce::String& id) const;
    void setPlain (const juce::String& id, float value);

    // What a roll can change, so Back can put it back.
    struct Snapshot
    {
        std::array<uint8_t, sub::maxChords> chords {};
        uint32_t seed = 1;
        float sound[sub::numLayers] {}, octave[sub::numLayers] {};
        float knobs[sub::numLayers][9] {};
    };
    Snapshot snapshot() const;
    void restore (const Snapshot&);

    sub::Engine engine;
    std::array<std::atomic<uint8_t>, sub::maxChords> chordSlots;
    std::atomic<uint32_t> seed { 1 };
    std::array<std::atomic<bool>, sub::numLayers + 1> locks {};
    std::vector<Snapshot> history;

    std::atomic<bool> ownPlaying { false }, restartOwn { false }, hostTransport { false };
    double ownBeat = 0.0;
    double sampleRateCopy = 48000.0;

    std::array<sub::MidiNote, 512> midiScratch {};
    std::vector<float> scratchRight;

    struct LayerRaw
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* level = nullptr;
        std::atomic<float>* sound = nullptr;
        std::atomic<float>* knobs[9] {};
        std::atomic<float>* octave = nullptr;
    };
    LayerRaw layerRaw[sub::numLayers];
    std::atomic<float>*mood, *key, *chords, *bars, *tempo, *variation, *arpRate, *space, *spaceSize, *volume,
                       *brightness, *softness, *motion, *density;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SublyteProcessor)
};
