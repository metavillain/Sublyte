#pragma once

#include <cstdint>

namespace sub
{
// rules.md "Sounds": every sound is a recording, a synth, or both, with a
// Real <-> Synth blend. The preset LISTS are PLACEHOLDERS (design.md #12):
// the names, what each is made of and the numbers wait for the owner's ears.
// Order is permanent once shipped: each layer's "sound" parameter stores the index.

enum class SynthKind : uint8_t
{
    none,
    pad,     // detuned morphing oscillators, filter, breath noise
    pluck,   // plucked string (Karplus-Strong); with sawari, the biwa's buzzing bridge
    bell,    // two-operator FM
    sitar    // the pluck with a broad buzzing bridge (jawari) and sympathetic strings
};

struct SoundPreset
{
    const char* name;
    int sample;          // SampleInstrument, or noSample
    SynthKind synth;
    float blend;         // 0 = all recording, 1 = all synth (when both exist)
    float shape;         // pad: 0 sine, 0.5 triangle, 1 saw; pluck: sawari buzz; bell: brightness of the strike
    float detune;        // cents, spread across the unison
    int unison;          // 1..7 oscillators
    float tone;          // 0..1 filter brightness
    float air;           // 0..1 breath noise
    float attack, decay, sustain, release;   // seconds, level
    float movement;      // 0..1 vibrato and slow drift
    float width;         // 0..1 stereo spread
    float send;          // 0..1 into the reverb
    float ratio;         // bell: modulator / carrier
    float gain;          // level trim, so presets sit at a similar loudness
};

int numPresets (int layer);
const SoundPreset& preset (int layer, int index);

// The deep editor's knobs. Each one moves the preset's own value: 0.5 = as the
// preset made it. Placeholder set of controls (design.md #13).
struct Knobs
{
    float blend = 0.5f, tone = 0.5f, attack = 0.5f, release = 0.5f, width = 0.5f,
          movement = 0.5f, air = 0.5f, shape = 0.5f, space = 0.5f;
    int octave = 0;
};

// A layer's sound, ready for the voices.
struct SoundSettings
{
    int sample = -1;
    SynthKind synth = SynthKind::none;
    float sampleMix = 0.0f, synthMix = 0.0f;
    float shape = 0.5f, detune = 0.0f;
    int unison = 1;
    float tone = 0.5f;          // resolved, 0..1
    float sampleDarken = 0.0f;  // 0..1: how far the Tone knob is below the middle
    float air = 0.0f;
    float attack = 0.01f, decay = 1.0f, sustain = 1.0f, release = 0.5f;
    float movement = 0.0f, width = 0.5f, send = 0.3f, ratio = 2.0f, gain = 1.0f;
    int octave = 0;
};

SoundSettings resolve (int layer, int presetIndex, const Knobs& knobs);

// rules.md "More strings and an instrument panel": an instrument is a finished
// sound by name, on every layer whose list offers it (Harp is on the Chords and
// on the Arpeggio). Blank Synth is not one: it is where a sound is built by hand.
enum class InstrumentGroup : uint8_t { bowed, plucked, keys, synth };
int numInstruments();
const char* instrumentName (int instrument);
InstrumentGroup instrumentGroup (int instrument);
const char* groupName (InstrumentGroup);            // "Bowed strings"
int instrumentOf (int layer, int presetIndex);      // -1: Blank Synth, or no such preset
int presetOf (int layer, int instrument);           // -1: this layer does not offer it

// Which instruments are on: bit i = instrument i.
using InstrumentMask = uint64_t;
constexpr InstrumentMask allInstruments = ~(InstrumentMask) 0;
bool isOn (InstrumentMask on, int instrument);

// rules.md "The dice roll the sounds too": the dice pick finished sounds only
// (never Blank Synth), never the sound already there, and only instruments that
// are on. Deterministic for a seed. Returns `current` if there is nothing else
// to pick.
bool diceCanPick (int layer, int presetIndex);
int rollSound (int layer, int current, uint32_t seed, InstrumentMask on = allInstruments);
} // namespace sub
