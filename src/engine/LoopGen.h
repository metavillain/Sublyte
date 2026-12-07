#pragma once

#include "Theory.h"

#include <array>
#include <cstdint>

namespace sub
{
// rules.md "What plays in the loop": the chords always, plus a drone, an
// arpeggio and a violin melody, each with its own on/off and volume.
// Order is permanent: parameter ids are built from these names.
enum Layer : uint8_t
{
    chordsLayer,
    droneLayer,
    arpLayer,
    melodyLayer,
    numLayers
};

const char* layerId (int layer);     // "chords", "drone", "arp", "melody" (parameter id prefixes)
const char* layerName (int layer);   // "Chords", "Drone", "Arpeggio", "Melody"

struct NoteEvent
{
    double start = 0.0;   // beats from the start of the pass
    double end = 0.0;     // may run past the end of the pass
    uint8_t layer = 0;
    uint8_t note = 0;
    float velocity = 0.0f;
};

// Settings that change the notes but are not part of the saved loop.
struct PlanSettings
{
    int arpRate = 1;          // 0 = quarter notes, 1 = eighths, 2 = sixteenths
    float variation = 0.5f;   // rules.md "Variation": 0 = identical passes
    double beatsPerBar = 4.0; // quarter notes per bar (from the DAW's time signature)
    float density = 0.5f;     // rules.md "More moods": below the middle thins the arpeggio and
                              // melody, above it adds an upper octave on the chords, then thirds
                              // under the melody. The middle changes nothing.

    bool operator== (const PlanSettings& o) const
    {
        return arpRate == o.arpRate && variation == o.variation && beatsPerBar == o.beatsPerBar
            && density == o.density;
    }
    bool operator!= (const PlanSettings& o) const { return ! (*this == o); }
};

// Every note of one pass of the loop. Fixed size, so the audio thread can
// build one without allocating.
struct PassPlan
{
    static constexpr int capacity = 2048;
    int64_t pass = -1;
    int count = 0;
    double length = 0.0;   // beats
    std::array<NoteEvent, capacity> events {};
};

double loopLengthBeats (const Loop& loop, double beatsPerBar);

// The dice: keeps the mood, key, chord count and bars per chord, and fills all
// eight chord slots from `seed`. The first `numChords` lead back into the first
// chord, so the loop closes smoothly. Never picks a diminished chord.
Loop roll (const Loop& base, uint32_t seed);

// Every chord the loop's scale offers on one step, for the chord menu.
int chordChoices (const Loop& loop, Chord* out, int maxOut);

// Builds pass number `pass` (0, 1, 2...). Deterministic: the same loop,
// settings and pass number always give the same notes, on every machine, in
// any order, so jumping around a DAW timeline replays exactly.
void buildPass (const Loop& loop, const PlanSettings& settings, int64_t pass, PassPlan& out);
} // namespace sub
