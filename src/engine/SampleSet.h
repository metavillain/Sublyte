#pragma once

#include <cmath>
#include <vector>

namespace sub
{
// The recorded instruments (rules.md "Sounds"). The ids match the first
// column of assets/samples/manifest.txt, written by tools/SampleBuilder.cpp.
enum SampleInstrument
{
    noSample = -1,
    stringsSample = 0,   // VSCO 2 cello, viola and violin sections, joined by register
    violinSample,        // VSCO 2 solo violin, arco with vibrato
    harpSample,
    pianoSample,         // upright piano, soft layer
    numSampleInstruments
};

const char* sampleInstrumentId (int instrument);   // "strings", "violin", "harp", "piano"

// One recorded note.
struct SampleZone
{
    float pitch = 60.0f;        // measured, fractional MIDI note
    double sampleRate = 44100.0;
    int length = 0;
    int loopStart = 0, loopEnd = 0;   // loopEnd > loopStart: sustains forever
    std::vector<float> left, right;

    bool loops() const { return loopEnd > loopStart; }
};

struct SampleSet
{
    std::vector<SampleZone> zones[numSampleInstruments];

    // The recording nearest in pitch (ties go to the lower one, which then
    // plays slightly sharp rather than flat). nullptr if none.
    const SampleZone* zoneFor (int instrument, float note) const
    {
        if (instrument < 0 || instrument >= numSampleInstruments) return nullptr;
        const SampleZone* best = nullptr;
        for (auto& z : zones[instrument])
            if (best == nullptr || std::abs (z.pitch - note) < std::abs (best->pitch - note)) best = &z;
        return best;
    }

    bool hasInstrument (int instrument) const
    {
        return instrument >= 0 && instrument < numSampleInstruments && ! zones[instrument].empty();
    }
};

inline const char* sampleInstrumentId (int instrument)
{
    static const char* ids[numSampleInstruments] = { "strings", "violin", "harp", "piano" };
    return instrument >= 0 && instrument < numSampleInstruments ? ids[instrument] : "";
}
} // namespace sub
