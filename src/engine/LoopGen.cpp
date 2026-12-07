#include "LoopGen.h"

#include "Rng.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace sub
{
namespace
{
const char* ids[numLayers]   = { "chords", "drone", "arp", "melody" };
const char* names[numLayers] = { "Chords", "Drone", "Arpeggio", "Melody" };

// How much a chord change likes each root movement, by scale steps up (0..6).
// Up a fourth (= down a fifth) is the strongest pull; repeats are never picked.
const int motion[7] = { 0, 12, 9, 15, 11, 10, 12 };

// Salts that keep each kind of choice on its own random stream, so adding a
// new kind of variation later does not change the existing ones.
enum Salt : uint64_t
{
    saltRoll = 0x524f4c4c,
    saltVoicing = 11,
    saltArpPattern = 12,
    saltPhrase = 13,
    saltDrone = 14,
    saltVelocity = 15,
    saltArp = 16,
    saltMelody = 17,
    saltThin = 18,      // Density below the middle; drawn only there, so the middle stays as it was
};

int clampInt (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// rules.md "Variation": same chords, gently varied. With variation at 0 every
// pass is identical; turned up, each pass picks one of up to `maxVariants`
// versions of the voicing, arpeggio and melody.
int variantCount (float variation, int maxVariants)
{
    return clampInt (1 + (int) std::lround (variation * (float) (maxVariants - 1)), 1, maxVariants);
}

int pickVariant (uint32_t seed, int64_t index, uint64_t salt, int count)
{
    if (count <= 1) return 0;
    Rng r (mixSeed (seed, (uint64_t) index, salt));
    return r.below (count);
}

int pitchClassOf (int note) { return ((note % 12) + 12) % 12; }

// Chord tones as pitch classes; returns how many.
int chordPitchClasses (const Loop& loop, const Chord& c, int* pcs)
{
    int tones[5];
    const int n = chordTones (loop, c, tones);
    for (int i = 0; i < n; ++i)
        pcs[i] = pitchClassOf (loop.key + tones[i]);
    return n;
}

bool contains (const int* values, int n, int v)
{
    for (int i = 0; i < n; ++i)
        if (values[i] == v) return true;
    return false;
}

// `steps` scale notes above (or below, if negative) `note`.
int stepInScale (const Loop& loop, int note, int steps)
{
    const int dir = steps > 0 ? 1 : -1;
    for (int s = 0; s != steps; s += dir)
    {
        do note += dir;
        while (! inScale (loop, pitchClassOf (note)));
    }
    return note;
}

constexpr int melodyLow = 67;   // G4
constexpr int melodyHigh = 86;  // up to C#6
constexpr int arpLow = 60;      // C4
constexpr int arpHigh = 86;
} // namespace

const char* layerId (int layer) { return ids[clampInt (layer, 0, numLayers - 1)]; }
const char* layerName (int layer) { return names[clampInt (layer, 0, numLayers - 1)]; }

double loopLengthBeats (const Loop& loop, double beatsPerBar)
{
    return clampInt (loop.numChords, minChords, maxChords) * clampInt (loop.barsPerChord, 1, 4)
         * (beatsPerBar > 0.0 ? beatsPerBar : 4.0);
}

Loop roll (const Loop& base, uint32_t seed)
{
    Loop l = base;
    l.seed = seed;
    l.numChords = clampInt (l.numChords, minChords, maxChords);
    const auto& m = mood (l.mood);
    Rng rng (mixSeed (seed, saltRoll));

    int used[7] = {};
    for (int i = 0; i < maxChords; ++i)
    {
        int w[7];
        for (int d = 0; d < 7; ++d)
        {
            int wt = isDiminished (l, d) ? 0 : m.degreeWeight[(size_t) d];
            if (i > 0)
            {
                wt *= motion[(d - l.chords[(size_t) i - 1].degree + 7) % 7];
                wt *= used[d] == 0 ? 10 : (used[d] == 1 ? 4 : 1);
                if (i == l.numChords - 1)   // the last chord leads back into the first
                    wt *= motion[(l.chords[0].degree - d + 7) % 7];
            }
            else if (d == 0)
            {
                wt = 0;   // the tonic is chosen by the 70% below
            }
            w[d] = wt;
        }

        int degree = 0;
        if (i == 0)
            degree = rng.percent (70) ? 0 : std::max (0, rng.pickWeighted (w, 7));
        else
            degree = std::max (0, rng.pickWeighted (w, 7));
        ++used[degree];

        const int s = std::max (0, rng.pickWeighted (m.shapeWeight.data(), (int) Shape::count));
        l.chords[(size_t) i] = { (uint8_t) degree, usableShape (l, degree, (Shape) s) };
    }
    return l;
}

int chordChoices (const Loop& loop, Chord* out, int maxOut)
{
    static const Shape order[] = { Shape::triad, Shape::seventh, Shape::add9, Shape::ninth, Shape::sus2, Shape::sus4 };
    int n = 0;
    for (int d = 0; d < 7; ++d)
    {
        if (isDiminished (loop, d)) continue;
        for (auto s : order)
            if (usableShape (loop, d, s) == s && n < maxOut)
                out[n++] = { (uint8_t) d, s };
    }
    return n;
}

void buildPass (const Loop& loopIn, const PlanSettings& settings, int64_t pass, PassPlan& out)
{
    Loop loop = loopIn;
    loop.numChords = clampInt (loop.numChords, minChords, maxChords);
    loop.barsPerChord = clampInt (loop.barsPerChord, 1, 4);
    loop.key = pitchClassOf (loop.key);

    const double bpb = settings.beatsPerBar > 0.0 ? settings.beatsPerBar : 4.0;
    const double chordLen = loop.barsPerChord * bpb;
    const float v = std::clamp (settings.variation, 0.0f, 1.0f);
    const float d = std::clamp (settings.density, 0.0f, 1.0f);
    // Density: how many arpeggio and melody notes are dropped (below the middle),
    // and which extra notes are added (above it).
    const float thin = d < 0.5f ? (0.5f - d) * 2.0f : 0.0f;    // 0..1
    const bool chordOctave = d >= 0.65f;
    const bool melodyThirds = d >= 0.85f;
    Rng thinner (mixSeed (loop.seed, (uint64_t) pass, saltThin));
    auto dropped = [&thinner, thin] (float most) { return thin > 0.0f && thinner.unit() < thin * most; };

    out.pass = pass;
    out.count = 0;
    out.length = chordLen * loop.numChords;

    auto add = [&out] (double start, double end, int layer, int note, float velocity)
    {
        if (out.count < PassPlan::capacity && note >= 0 && note < 128 && end > start)
            out.events[(size_t) out.count++] = { start, end, (uint8_t) layer, (uint8_t) note, velocity };
    };

    const int voicingVariant = pickVariant (loop.seed, pass, saltVoicing, variantCount (v, 4));
    const int arpVariant     = pickVariant (loop.seed, pass, saltArpPattern, variantCount (v, 4));
    const int phraseVariant  = pickVariant (loop.seed, pass / 2, saltPhrase, variantCount (v, 4));
    const bool droneOctave   = v > 0.0f && pickVariant (loop.seed, pass, saltDrone, 3) == 0;
    Rng soft (mixSeed (loop.seed, (uint64_t) pass, saltVelocity));

    // Drone: the key's tonic, held for the whole pass. The next pass starts the
    // same note at the same instant, so it ties over instead of restarting.
    const int tonic = 36 + loop.key;   // C2..B2
    add (0.0, out.length, droneLayer, tonic, 0.8f);
    if (droneOctave)
        add (0.0, out.length, droneLayer, tonic + 12, 0.45f);

    // Chords: the root low (G2..F#3), the other tones gathered around a centre
    // that moves a little from pass to pass. Notes two chords share tie over.
    static const int centres[4] = { 64, 67, 62, 69 };
    const int centre = centres[voicingVariant];
    for (int i = 0; i < loop.numChords; ++i)
    {
        int tones[5];
        const int nt = chordTones (loop, loop.chords[(size_t) i], tones);
        const int rootPc = pitchClassOf (loop.key + tones[0]);
        int notes[7];
        int nn = 0;
        notes[nn++] = 43 + pitchClassOf (rootPc - 7);
        for (int t = 1; t < nt; ++t)
        {
            const int pc = pitchClassOf (loop.key + tones[t]);
            int note = centre - 6 + pitchClassOf (pc - (centre - 6));
            for (int k = 0; k < nn; ++k)
                if (std::abs (notes[k] - note) <= 1) { note += 12; break; }
            notes[nn++] = note;
        }
        if (voicingVariant == 1)   // an open voicing: the root again, an octave up
            notes[nn++] = notes[0] + 12;

        const float velocity = 0.66f + v * 0.16f * (soft.unit() * 2.0f - 1.0f);
        for (int k = 0; k < nn; ++k)
            add (i * chordLen, (i + 1) * chordLen, chordsLayer, notes[k], velocity);
        if (chordOctave)   // Density above the middle: the top note again, an octave up, softer
            add (i * chordLen, (i + 1) * chordLen, chordsLayer, *std::max_element (notes, notes + nn) + 12, velocity * 0.6f);
    }

    // Arpeggio: the chord's tones across two octaves, in a pattern that changes
    // from pass to pass (up, up-and-down, down, wandering).
    static const double steps[3] = { 1.0, 0.5, 0.25 };
    const double step = steps[clampInt (settings.arpRate, 0, 2)];
    const int nSteps = (int) std::floor (chordLen / step + 1.0e-9);
    for (int i = 0; i < loop.numChords; ++i)
    {
        int pcs[5];
        const int npc = chordPitchClasses (loop, loop.chords[(size_t) i], pcs);
        int pool[32];
        int np = 0;
        for (int n = arpLow; n < arpHigh && np < 32; ++n)
            if (contains (pcs, npc, pitchClassOf (n))) pool[np++] = n;
        if (np == 0) continue;

        Rng arp (mixSeed (loop.seed, (uint64_t) (pass * 64 + i), saltArp));
        int idx = np / 2;
        for (int s = 0; s < nSteps; ++s)
        {
            const int walk = (arp.below (2) == 0 ? -1 : 1) * (1 + arp.below (2));
            const bool skip = s > 0 && arp.percent ((int) std::lround (v * 15.0f));
            const float accent = std::fmod (s * step, 1.0) < 1.0e-9 ? 0.1f : 0.0f;
            const float velocity = 0.5f + accent + soft.unit() * 0.08f;

            int k = 0;
            switch (arpVariant)
            {
                case 0: k = s % np; break;
                case 1:
                {
                    const int period = np > 1 ? 2 * (np - 1) : 1;
                    const int m = s % period;
                    k = m < np ? m : period - m;
                    break;
                }
                case 2: k = np - 1 - (s % np); break;
                default:
                    idx += walk;
                    if (idx < 0) idx = -idx;
                    if (idx >= np) idx = 2 * (np - 1) - idx;
                    idx = clampInt (idx, 0, np - 1);
                    k = idx;
                    break;
            }
            // The first note of each chord always plays, however thin.
            if (! skip && ! (s > 0 && dropped (0.75f)))
                add (i * chordLen + s * step, i * chordLen + (s + 3) * step, arpLayer, pool[k], velocity);
        }
    }

    // Melody: slow, long notes. Each chord starts on one of its own tones; the
    // notes between move by step through the scale. Passes come in pairs of
    // the same phrase (A A B B...), so a line can be learned and answered.
    {
        struct Rhythm { int count; double at[2]; double len[2]; };
        static const Rhythm rhythms[6] = {
            { 0, {}, {} },                              // rest
            { 1, { 0.0 }, { 1.0 } },                    // whole bar
            { 2, { 0.0, 0.5 }, { 0.5, 0.5 } },         // two halves
            { 2, { 0.0, 0.75 }, { 0.75, 0.25 } },      // long, short
            { 1, { 0.25 }, { 0.75 } },                  // late entry
            { 2, { 0.0, 0.375 }, { 0.375, 0.625 } },   // short, long
        };
        static const int rhythmWeights[6] = { 25, 25, 20, 15, 10, 5 };
        static const int stepWeights[4] = { 2, 4, 4, 2 };
        static const int stepSizes[4] = { -2, -1, 1, 2 };

        Rng mel (mixSeed (loop.seed, (uint64_t) phraseVariant, saltMelody));
        int prev = 74;
        for (int i = 0; i < loop.numChords; ++i)
        {
            int pcs[5];
            const int npc = chordPitchClasses (loop, loop.chords[(size_t) i], pcs);
            for (int b = 0; b < loop.barsPerChord; ++b)
            {
                int r = mel.pickWeighted (rhythmWeights, 6);
                if (r == 0 && i == 0 && b == 0) r = 1;   // the melody always opens the loop
                const double barStart = i * chordLen + b * bpb;
                for (int j = 0; j < rhythms[r].count; ++j)
                {
                    int target = prev;
                    const bool chordStart = b == 0 && j == 0;
                    if (chordStart)
                    {
                        // nearest chord tone, sometimes the second nearest
                        int best = -1, second = -1;
                        for (int n = melodyLow; n < melodyHigh; ++n)
                        {
                            if (! contains (pcs, npc, pitchClassOf (n))) continue;
                            if (best < 0 || std::abs (n - prev) < std::abs (best - prev)) { second = best; best = n; }
                            else if (second < 0 || std::abs (n - prev) < std::abs (second - prev)) second = n;
                        }
                        const bool useSecond = mel.percent (30);
                        target = (useSecond && second >= 0) ? second : (best >= 0 ? best : prev);
                    }
                    else
                    {
                        const int stepPick = std::max (0, mel.pickWeighted (stepWeights, 4));
                        target = stepInScale (loop, prev, stepSizes[stepPick]);
                        if (target < melodyLow || target >= melodyHigh)
                            target = stepInScale (loop, prev, -stepSizes[stepPick]);
                    }
                    const float velocity = 0.6f + mel.unit() * 0.12f;
                    const double start = barStart + rhythms[r].at[j] * bpb;
                    const double end = barStart + (rhythms[r].at[j] + rhythms[r].len[j]) * bpb;
                    // Thinned notes leave a gap; the line carries on from them, so its shape stays.
                    const bool opensLoop = i == 0 && b == 0 && j == 0;
                    if (opensLoop || ! dropped (chordStart ? 0.3f : 0.6f))
                    {
                        add (start, end, melodyLayer, target, velocity);
                        if (melodyThirds && chordStart)   // Density near the top: a third under the melody
                            add (start, end, melodyLayer, stepInScale (loop, target, -2), velocity * 0.7f);
                    }
                    prev = target;
                }
            }
        }
    }

    std::sort (out.events.begin(), out.events.begin() + out.count, [] (const NoteEvent& a, const NoteEvent& b)
    {
        if (a.start != b.start) return a.start < b.start;
        if (a.layer != b.layer) return a.layer < b.layer;
        if (a.note != b.note) return a.note < b.note;
        return a.end < b.end;
    });
}
} // namespace sub
