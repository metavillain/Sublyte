#pragma once

#include "LoopGen.h"
#include "Reverb.h"
#include "SampleSet.h"
#include "Sounds.h"
#include "Voice.h"

#include <atomic>
#include <vector>

namespace sub
{
// Where the music is. In a DAW this comes from the DAW (rules.md "In a DAW":
// follow the DAW); in the standalone app from Sublyte's own play button.
struct Transport
{
    bool playing = false;
    double ppq = 0.0;          // position in quarter notes
    double bpm = 70.0;
    double beatsPerBar = 4.0;  // quarter notes per bar
};

// A note from a MIDI keyboard. Live notes play the Chords sound over the loop:
// a PLACEHOLDER until design.md #10 is answered.
struct MidiNote
{
    enum Kind : uint8_t { noteOn, noteOff, sustainOn, sustainOff, allOff };
    int offset = 0;
    Kind kind = noteOn;
    uint8_t note = 0;
    float velocity = 0.0f;
};

struct LayerParams
{
    bool on = true;
    float level = 0.7f;
    int preset = 0;
    Knobs knobs;
};

struct EngineParams
{
    LayerParams layers[numLayers];
    int arpRate = 1;
    float variation = 0.5f;
    float space = 0.45f;       // how much reverb is heard
    float spaceSize = 0.7f;
    float volume = 0.8f;
    // Mood knobs (rules.md "More moods"): shift every layer at once; 0.5 = no change.
    float brightness = 0.5f;   // each layer's Tone
    float softness = 0.5f;     // each layer's Attack and Release
    float motion = 0.5f;       // each layer's Movement
    float density = 0.5f;      // PlanSettings::density
};

// A layer's knobs with the mood knobs applied.
Knobs withMoodKnobs (const Knobs& knobs, const EngineParams& params);

// Read by the screen from another thread.
struct EngineStatus
{
    std::atomic<int> chord { -1 };          // which chord is sounding, -1 when stopped
    std::atomic<float> chordProgress { 0.0f };
    std::atomic<float> loopProgress { 0.0f };
    std::atomic<int64_t> pass { -1 };
    std::atomic<bool> playing { false };
    std::atomic<float> peak { 0.0f };
    std::atomic<float> layerLevel[numLayers] {};   // each layer's peak in the last block, after its volume (the UI's glow)
};

class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlockSize);
    void setSamples (const SampleSet* samples) { sampleSet = samples; }

    // Audio thread only, before process().
    void setLoop (const Loop& loop);
    void setParams (const EngineParams& params);

    // Writes n samples (replacing what is in L and R).
    void process (float* L, float* R, int n, const Transport& transport, const MidiNote* midi, int numMidi);

    void allNotesOff();
    const Loop& currentLoop() const { return loop; }
    int activeVoiceCount() const;

    EngineStatus status;

private:
    struct Active
    {
        bool used = false;
        uint8_t layer = 0, note = 0;
        double end = 0.0;      // absolute beat
        float velocity = 0.0f;
        Voice* voice = nullptr;
        uint64_t order = 0;    // the voice's start order, so a stolen voice is left alone
        bool started = false;
        uint32_t gen = 0;      // bumped when the slot is reused, so old actions miss it
    };

    struct Action
    {
        enum Kind : uint8_t { startActive, releaseActive, liveOn, liveOff, liveSustain, liveRelease, liveAllOff };
        int offset = 0;
        Kind kind = startActive;
        int index = 0;         // active slot or note
        float velocity = 0.0f;
        uint32_t gen = 0;
    };

    void processChunk (float* L, float* R, int n, const Transport& t, const MidiNote* midi, int numMidi, int midiBase);
    void apply (const Action& a);
    const PassPlan& planFor (int64_t pass);
    void invalidatePlans();
    void scheduleSequence (const Transport& t, int n);
    void chase (double beat, int onlyLayer);
    void releaseSequenced (int onlyLayer);
    int newActive (int layer, int note, double end, float velocity);
    void addAction (const Action& a);
    Voice* allocate (std::vector<Voice>& pool);
    void startActive (Active& a);
    void renderVoices (int from, int to);

    double sr = 48000.0;
    int maxBlock = 512;
    const SampleSet* sampleSet = nullptr;

    Loop loop;
    PlanSettings plan;
    EngineParams params;
    SoundSettings layerSound[numLayers];
    bool loopDirty = true, plansDirty = true, snapGains = true;
    bool chaseLayer[numLayers] {};

    PassPlan plans[2];

    std::vector<Voice> pools[numLayers];
    std::vector<Voice> live;
    bool liveHeld[128] {}, liveSustained[128] {}, sustainPedal = false;
    uint64_t voiceOrder = 0;
    uint32_t voiceSeed = 1;

    static constexpr int maxActive = 512;
    Active actives[maxActive];

    static constexpr int maxActions = 1024;
    Action actions[maxActions];
    int numActions = 0;

    std::vector<float> busL[numLayers], busR[numLayers], liveL, liveR, sendL, sendR, wetL, wetR;
    Smoothed layerGain[numLayers], liveGain, spaceGain, masterGain;
    Reverb reverb;

    bool wasPlaying = false;
    double expectedBeat = 0.0;
    double lastBeatsPerBar = 4.0;
};
} // namespace sub
