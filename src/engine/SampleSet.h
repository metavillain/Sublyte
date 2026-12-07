#pragma once

#include <cmath>
#include <cstdint>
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
    // rules.md "More strings and an instrument panel" (append only: the ids
    // below are permanent)
    violasSample,        // VSCO 2 viola section
    cellosSample,        // VSCO 2 cello section
    celloSample,         // Karoryfer x bigcat solo cello
    erhuSample,          // the Aliexpress erhu (sfzinstruments)
    danTranhSample,      // VCSL dan tranh
    psalterySample,      // VCSL bowed psaltery
    lyreSample,          // Cithara Barbarica, a medieval lyre (sfzinstruments)
    zitherSample,        // the Hungarian zither's melody strings (sfzinstruments)
    numSampleInstruments
};

const char* sampleInstrumentId (int instrument);   // "strings", "violin", "harp", "piano", ...

// One recorded note.
struct SampleZone
{
    float pitch = 60.0f;        // measured, fractional MIDI note
    double sampleRate = 44100.0;
    int length = 0;
    int loopStart = 0, loopEnd = 0;   // loopEnd > loopStart: sustains forever
    // 16-bit, like the recordings themselves: half the memory of float, which
    // matters with a dozen instruments held in memory.
    std::vector<int16_t> left, right;
    static constexpr float toFloat = 1.0f / 32767.0f;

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
    static const char* ids[numSampleInstruments] = { "strings", "violin", "harp", "piano",
                                                     "violas", "cellos", "cello", "erhu",
                                                     "dantranh", "psaltery", "lyre", "zither" };
    return instrument >= 0 && instrument < numSampleInstruments ? ids[instrument] : "";
}
} // namespace sub
