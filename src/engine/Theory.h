#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace sub
{
// ---------------------------------------------------------------------------
// Moods. rules.md: "the feel is picked with mood words; each mood picks a scale
// and a chord style; the key is shown and can be changed".
// The list itself is a PLACEHOLDER (rules.md Placeholders, design.md #11).
// Its order is permanent once shipped: the "mood" parameter stores the index.
// ---------------------------------------------------------------------------
enum class Shape : uint8_t
{
    triad,     // 1 3 5
    seventh,   // 1 3 5 7
    add9,      // 1 3 5 9
    ninth,     // 1 3 5 7 9
    sus2,      // 1 2 5
    sus4,      // 1 4 5
    count
};

struct Mood
{
    const char* name;
    const char* scaleName;          // shown next to the key: "D dorian"
    std::array<int, 7> scale;       // semitones above the key
    std::array<int, 7> degreeWeight;// how often each chord of the scale is picked (0 = never)
    std::array<int, (int) Shape::count> shapeWeight;
    // The mood's atmosphere (rules.md "More moods"): clicking the mood sets these.
    double tempo;   // BPM, for the standalone's own transport
    float space;    // how much reverb is heard, 0..1
    float size;     // how big the space is, 0..1
};

constexpr int numMoods = 9;
const Mood& mood (int index);
const char* moodName (int index);

// A chord: which step of the mood's scale it is built on, and its shape.
// Stored this way (not as notes) so changing the key moves the whole loop and
// changing the mood plays the same steps in the new scale.
struct Chord
{
    uint8_t degree = 0;   // 0..6
    Shape shape = Shape::triad;

    bool operator== (const Chord& o) const { return degree == o.degree && shape == o.shape; }
    bool operator!= (const Chord& o) const { return ! (*this == o); }
};

constexpr int maxChords = 8;
constexpr int minChords = 2;

// Everything that decides which notes a loop plays.
struct Loop
{
    int mood = 0;
    int key = 2;             // 0 = C .. 11 = B
    int numChords = 4;       // 2..8
    int barsPerChord = 2;    // 1, 2 or 4
    std::array<Chord, maxChords> chords {};
    uint32_t seed = 1;       // the roll; also seeds the variation on every pass

    bool operator== (const Loop& o) const
    {
        return mood == o.mood && key == o.key && numChords == o.numChords && barsPerChord == o.barsPerChord
            && chords == o.chords && seed == o.seed;
    }
    bool operator!= (const Loop& o) const { return ! (*this == o); }
};

// Chord tones as semitones above the key's tonic (not reduced to one octave:
// a ninth is 14 above the chord root). Returns how many were written (max 5).
int chordTones (const Loop& loop, const Chord& chord, int* out);

// Pitch class of the chord root, 0..11.
int chordRootPitchClass (const Loop& loop, const Chord& chord);

// "Dm7", "Bbmaj7", "Gsus2"...
std::string chordName (const Loop& loop, const Chord& chord);

// "C", "Db", ... spelled for the loop's key and mood.
std::string noteName (const Loop& loop, int pitchClass);

// "D dorian"
std::string keyName (const Loop& loop);

// Is the chord diminished in this mood's scale? The dice never pick one.
bool isDiminished (const Loop& loop, int degree);

// A shape the scale allows on this degree (sus2 on a step that is a half-step
// away is not one); falls back to the triad.
Shape usableShape (const Loop& loop, int degree, Shape wanted);

// True if the pitch class is in the loop's scale.
bool inScale (const Loop& loop, int pitchClass);
} // namespace sub
