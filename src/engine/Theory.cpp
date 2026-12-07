#include "Theory.h"

namespace sub
{
namespace
{
// PLACEHOLDER mood insides (rules.md "More moods", design.md #11). The names and
// their order are permanent from 0.1.0: the "mood" parameter stores the index.
// Append only. The first mood's atmosphere is also the parameters' defaults.
//                     scale                        I  ii iii IV  V  vi vii      triad 7th add9 9th sus2 sus4   BPM  space size
const Mood moods[numMoods] = {
    { "Calm",     "major",      { 0, 2, 4, 5, 7, 9, 11 }, { 10, 6, 4, 9, 6, 9, 0 }, { 20, 30, 40, 0, 10, 0 },   64.0, 0.60f, 0.85f },
    { "Hopeful",  "mixolydian", { 0, 2, 4, 5, 7, 9, 10 }, { 10, 5, 0, 9, 6, 5, 9 }, { 30, 10, 35, 0, 15, 10 },  72.0, 0.50f, 0.75f },
    { "Dreamy",   "lydian",     { 0, 2, 4, 6, 7, 9, 11 }, { 10, 9, 4, 0, 6, 7, 5 }, { 10, 40, 20, 20, 10, 0 },  60.0, 0.70f, 0.95f },
    { "Wistful",  "dorian",     { 0, 2, 3, 5, 7, 9, 10 }, { 10, 5, 6, 9, 6, 0, 8 }, { 10, 40, 25, 15, 10, 0 },  66.0, 0.60f, 0.85f },
    { "Dark",     "minor",      { 0, 2, 3, 5, 7, 8, 10 }, { 10, 0, 7, 8, 5, 9, 8 }, { 25, 30, 25, 0, 20, 0 },   58.0, 0.65f, 0.95f },
    { "Floating", "major",      { 0, 2, 4, 5, 7, 9, 11 }, { 10, 7, 2, 9, 0, 8, 0 }, { 5, 10, 40, 10, 35, 0 },   56.0, 0.75f, 1.00f },
    { "Nocturne", "minor",      { 0, 2, 3, 5, 7, 8, 10 }, { 10, 0, 6, 9, 4, 9, 6 }, { 5, 45, 10, 35, 5, 0 },    60.0, 0.65f, 0.90f },
    { "Ancient",  "phrygian",   { 0, 1, 3, 5, 7, 8, 10 }, { 10, 9, 6, 8, 0, 7, 6 }, { 35, 10, 10, 0, 25, 20 },  62.0, 0.60f, 0.90f },
    { "Glow",     "major",      { 0, 2, 4, 5, 7, 9, 11 }, { 10, 5, 3, 10, 4, 7, 0 },{ 10, 45, 30, 15, 0, 0 },   68.0, 0.55f, 0.80f },
};

// Where the mood's scale starts inside its parent major scale, for spelling
// notes with sharps or flats (D dorian is spelled like C major).
int parentOffset (int moodIndex)
{
    static const int offsets[numMoods] = { 0, 7, 5, 2, 9, 0, 9, 4, 0 };
    return offsets[moodIndex];
}

const char* sharpNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char* flatNames[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

int clampMood (int m) { return m < 0 ? 0 : (m >= numMoods ? numMoods - 1 : m); }

// Scale step `steps` above `degree`, in semitones above the tonic (may exceed 12).
int stepAbove (const Mood& m, int degree, int steps)
{
    const int idx = degree + steps;
    return m.scale[(size_t) (idx % 7)] + 12 * (idx / 7);
}

int interval (const Mood& m, int degree, int steps)
{
    return stepAbove (m, degree, steps) - m.scale[(size_t) degree];
}
} // namespace

const Mood& mood (int index) { return moods[clampMood (index)]; }
const char* moodName (int index) { return moods[clampMood (index)].name; }

bool isDiminished (const Loop& loop, int degree)
{
    return interval (mood (loop.mood), degree % 7, 4) == 6;
}

bool inScale (const Loop& loop, int pitchClass)
{
    const auto& m = mood (loop.mood);
    const int rel = ((pitchClass - loop.key) % 12 + 12) % 12;
    for (int s : m.scale)
        if (s == rel) return true;
    return false;
}

Shape usableShape (const Loop& loop, int degree, Shape wanted)
{
    const auto& m = mood (loop.mood);
    degree %= 7;
    switch (wanted)
    {
        case Shape::sus2:  return interval (m, degree, 1) == 2 ? wanted : Shape::triad;
        case Shape::sus4:  return interval (m, degree, 3) == 5 ? wanted : Shape::triad;
        case Shape::add9:  return interval (m, degree, 8) == 14 ? wanted : Shape::triad;
        case Shape::ninth: return interval (m, degree, 8) == 14 ? wanted : Shape::seventh;
        case Shape::triad:
        case Shape::seventh:
        case Shape::count:
        default: return wanted == Shape::count ? Shape::triad : wanted;
    }
}

int chordTones (const Loop& loop, const Chord& chord, int* out)
{
    const auto& m = mood (loop.mood);
    const int d = chord.degree % 7;
    Shape shape = usableShape (loop, d, chord.shape);
    // A chord that comes out diminished (only after a mood change: the dice
    // never pick one) is played as a soft half-diminished seventh.
    if (isDiminished (loop, d) && shape != Shape::seventh && shape != Shape::ninth)
        shape = Shape::seventh;

    int n = 0;
    out[n++] = stepAbove (m, d, 0);
    switch (shape)
    {
        case Shape::sus2:    out[n++] = stepAbove (m, d, 1); break;
        case Shape::sus4:    out[n++] = stepAbove (m, d, 3); break;
        case Shape::triad:
        case Shape::seventh:
        case Shape::add9:
        case Shape::ninth:
        case Shape::count:
        default:             out[n++] = stepAbove (m, d, 2); break;
    }
    out[n++] = stepAbove (m, d, 4);
    if (shape == Shape::seventh || shape == Shape::ninth) out[n++] = stepAbove (m, d, 6);
    if (shape == Shape::add9 || shape == Shape::ninth)    out[n++] = stepAbove (m, d, 8);
    return n;
}

int chordRootPitchClass (const Loop& loop, const Chord& chord)
{
    return (loop.key + mood (loop.mood).scale[(size_t) (chord.degree % 7)]) % 12;
}

std::string noteName (const Loop& loop, int pitchClass)
{
    const int parent = ((loop.key - parentOffset (clampMood (loop.mood))) % 12 + 12) % 12;
    const bool flats = parent == 5 || parent == 10 || parent == 3 || parent == 8 || parent == 1;
    pitchClass = (pitchClass % 12 + 12) % 12;
    return flats ? flatNames[pitchClass] : sharpNames[pitchClass];
}

std::string keyName (const Loop& loop)
{
    return noteName (loop, loop.key) + " " + mood (loop.mood).scaleName;
}

std::string chordName (const Loop& loop, const Chord& chord)
{
    int tones[5];
    const int n = chordTones (loop, chord, tones);
    bool has[12] = {};
    for (int i = 1; i < n; ++i)
        has[((tones[i] - tones[0]) % 12 + 12) % 12] = true;

    std::string suffix;
    const bool major = has[4], minor = has[3] && ! has[4];
    const bool ninth = has[2] && (major || minor);
    if (! major && ! minor)
        suffix = has[5] ? "sus4" : "sus2";
    else if (major)
        suffix = has[11] ? (ninth ? "maj9" : "maj7") : has[10] ? (ninth ? "9" : "7") : (ninth ? "add9" : "");
    else if (has[6])
        suffix = has[10] ? "m7b5" : "dim";
    else
        suffix = has[11] ? "m(maj7)" : has[10] ? (ninth ? "m9" : "m7") : (ninth ? "m(add9)" : "m");

    return noteName (loop, chordRootPitchClass (loop, chord)) + suffix;
}
} // namespace sub
