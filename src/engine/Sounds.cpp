#include "Sounds.h"

#include "LoopGen.h"
#include "Rng.h"
#include "SampleSet.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sub
{
namespace
{
using K = SynthKind;
constexpr int S = stringsSample, V = violinSample, H = harpSample, P = pianoSample, N = noSample;
constexpr int VA = violasSample, CS = cellosSample, SC = celloSample, ER = erhuSample,
              DT = danTranhSample, PS = psalterySample, LY = lyreSample, ZI = zitherSample;

// PLACEHOLDER presets (design.md #12). Append only. The rows after Blank Synth
// are rules.md "More strings and an instrument panel"; which layers offer each
// is placeholder too, chosen by where the recording's notes reach.
//  name                sample synth     blend shape detune uni tone  air   att    dec  sus   rel   move  width send  ratio gain
const SoundPreset chordSounds[] = {
    { "Strings",          S,  K::pad,   0.25f, 0.85f, 14.0f, 5, 0.45f, 0.10f, 1.2f,  1.0f, 1.0f, 2.5f, 0.30f, 0.70f, 0.55f, 2.0f, 1.0f },
    { "Warm Pad",         S,  K::pad,   1.00f, 0.75f, 18.0f, 6, 0.35f, 0.15f, 2.0f,  1.0f, 1.0f, 3.0f, 0.35f, 0.80f, 0.60f, 2.0f, 1.0f },
    { "Glass Pad",        N,  K::pad,   1.00f, 0.45f,  8.0f, 4, 0.70f, 0.35f, 1.5f,  1.0f, 1.0f, 3.5f, 0.40f, 0.90f, 0.70f, 2.0f, 0.9f },
    { "Piano",            P,  K::bell,  0.10f, 0.30f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 3.5f, 0.0f, 1.2f, 0.05f, 0.60f, 0.50f, 2.0f, 1.0f },
    { "Harp",             H,  K::pluck, 0.10f, 0.00f,  0.0f, 1, 0.55f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Blank Synth",      N,  K::pad,   1.00f, 1.00f,  0.0f, 1, 0.50f, 0.00f, 0.05f, 0.5f, 0.8f, 0.5f, 0.00f, 0.30f, 0.30f, 2.0f, 0.8f },
    { "Viola Section",    VA, K::pad,   0.25f, 0.80f, 12.0f, 4, 0.45f, 0.10f, 1.2f,  1.0f, 1.0f, 2.5f, 0.30f, 0.70f, 0.55f, 2.0f, 1.0f },
    { "Cello Section",    CS, K::pad,   0.25f, 0.75f, 12.0f, 4, 0.38f, 0.08f, 1.4f,  1.0f, 1.0f, 2.8f, 0.25f, 0.65f, 0.55f, 2.0f, 1.0f },
    { "Dan Tranh",        DT, K::pluck, 0.10f, 0.05f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
};

const SoundPreset droneSounds[] = {
    { "Cello Drone",      S,  K::pad,   0.30f, 0.70f,  6.0f, 3, 0.30f, 0.05f, 3.0f,  1.0f, 1.0f, 4.0f, 0.15f, 0.50f, 0.40f, 2.0f, 1.0f },
    { "Deep Pad",         S,  K::pad,   1.00f, 0.60f, 10.0f, 4, 0.25f, 0.10f, 4.0f,  1.0f, 1.0f, 5.0f, 0.20f, 0.60f, 0.45f, 2.0f, 1.0f },
    { "Sub Hum",          N,  K::pad,   1.00f, 0.00f,  0.0f, 1, 0.30f, 0.00f, 3.0f,  1.0f, 1.0f, 4.0f, 0.05f, 0.10f, 0.20f, 2.0f, 1.0f },
    { "Blank Synth",      N,  K::pad,   1.00f, 1.00f,  0.0f, 1, 0.50f, 0.00f, 0.05f, 0.5f, 0.8f, 0.5f, 0.00f, 0.30f, 0.30f, 2.0f, 0.8f },
    { "Solo Cello",       SC, K::pad,   0.15f, 0.80f,  4.0f, 2, 0.35f, 0.05f, 2.5f,  1.0f, 1.0f, 4.0f, 0.20f, 0.40f, 0.40f, 2.0f, 1.0f },
    { "Cello Section",    CS, K::pad,   0.25f, 0.75f,  8.0f, 3, 0.30f, 0.05f, 3.0f,  1.0f, 1.0f, 4.0f, 0.15f, 0.55f, 0.40f, 2.0f, 1.0f },
};

const SoundPreset arpSounds[] = {
    { "Harp",             H,  K::pluck, 0.10f, 0.00f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Piano",            P,  K::bell,  0.10f, 0.30f,  0.0f, 1, 0.55f, 0.00f, 0.002f, 3.5f, 0.0f, 1.2f, 0.05f, 0.60f, 0.50f, 2.0f, 1.0f },
    { "Biwa",             N,  K::pluck, 1.00f, 0.70f,  0.0f, 1, 0.70f, 0.00f, 0.002f, 3.0f, 1.0f, 0.8f, 0.05f, 0.50f, 0.45f, 2.0f, 1.0f },
    { "Glass Bells",      N,  K::bell,  1.00f, 0.60f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 4.0f, 0.0f, 2.0f, 0.05f, 0.70f, 0.65f, 3.5f, 0.9f },
    { "Soft Pluck",       N,  K::pluck, 1.00f, 0.00f,  0.0f, 1, 0.35f, 0.00f, 0.002f, 2.5f, 1.0f, 1.0f, 0.05f, 0.50f, 0.50f, 2.0f, 1.0f },
    { "Blank Synth",      N,  K::pad,   1.00f, 1.00f,  0.0f, 1, 0.50f, 0.00f, 0.01f, 0.5f, 0.6f, 0.5f, 0.00f, 0.30f, 0.30f, 2.0f, 0.8f },
    { "Dan Tranh",        DT, K::pluck, 0.10f, 0.05f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Medieval Lyre",    LY, K::pluck, 0.10f, 0.00f,  0.0f, 1, 0.55f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Hungarian Zither", ZI, K::pluck, 0.10f, 0.05f,  0.0f, 1, 0.65f, 0.00f, 0.002f, 3.5f, 1.0f, 1.3f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Sitar",            N,  K::sitar, 1.00f, 0.80f,  0.0f, 1, 0.70f, 0.00f, 0.002f, 3.5f, 1.0f, 1.0f, 0.10f, 0.50f, 0.45f, 2.0f, 1.0f },
};

const SoundPreset melodySounds[] = {
    { "Solo Violin",      V,  K::pad,   0.10f, 0.80f,  4.0f, 2, 0.55f, 0.05f, 0.25f, 1.0f, 1.0f, 1.2f, 0.25f, 0.40f, 0.60f, 2.0f, 1.0f },
    { "Violin + Air",     V,  K::pad,   0.40f, 0.45f,  6.0f, 3, 0.60f, 0.40f, 0.60f, 1.0f, 1.0f, 2.0f, 0.30f, 0.60f, 0.65f, 2.0f, 1.0f },
    { "Biwa",             N,  K::pluck, 1.00f, 0.70f,  0.0f, 1, 0.70f, 0.00f, 0.002f, 3.0f, 1.0f, 0.8f, 0.05f, 0.50f, 0.45f, 2.0f, 1.0f },
    { "Glass Bells",      N,  K::bell,  1.00f, 0.60f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 4.0f, 0.0f, 2.0f, 0.05f, 0.70f, 0.65f, 3.5f, 0.9f },
    { "Soft Lead",        N,  K::pad,   1.00f, 0.45f,  5.0f, 2, 0.45f, 0.15f, 0.30f, 1.0f, 1.0f, 1.5f, 0.50f, 0.40f, 0.55f, 2.0f, 1.0f },
    { "Blank Synth",      N,  K::pad,   1.00f, 1.00f,  0.0f, 1, 0.50f, 0.00f, 0.05f, 0.5f, 0.8f, 0.5f, 0.00f, 0.30f, 0.30f, 2.0f, 0.8f },
    { "Erhu",             ER, K::pad,   0.12f, 0.90f,  3.0f, 1, 0.55f, 0.05f, 0.25f, 1.0f, 1.0f, 1.2f, 0.35f, 0.35f, 0.60f, 2.0f, 1.0f },
    { "Solo Cello",       SC, K::pad,   0.12f, 0.80f,  4.0f, 2, 0.45f, 0.05f, 0.30f, 1.0f, 1.0f, 1.4f, 0.25f, 0.40f, 0.60f, 2.0f, 1.0f },
    { "Viola Section",    VA, K::pad,   0.20f, 0.80f,  8.0f, 3, 0.50f, 0.08f, 0.40f, 1.0f, 1.0f, 1.6f, 0.25f, 0.55f, 0.60f, 2.0f, 1.0f },
    { "Bowed Psaltery",   PS, K::pad,   0.15f, 0.30f,  6.0f, 2, 0.60f, 0.20f, 0.50f, 1.0f, 1.0f, 2.0f, 0.15f, 0.55f, 0.65f, 2.0f, 1.0f },
    { "Dan Tranh",        DT, K::pluck, 0.10f, 0.05f,  0.0f, 1, 0.60f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Medieval Lyre",    LY, K::pluck, 0.10f, 0.00f,  0.0f, 1, 0.55f, 0.00f, 0.002f, 4.0f, 1.0f, 1.5f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Hungarian Zither", ZI, K::pluck, 0.10f, 0.05f,  0.0f, 1, 0.65f, 0.00f, 0.002f, 3.5f, 1.0f, 1.3f, 0.05f, 0.60f, 0.55f, 2.0f, 1.0f },
    { "Sitar",            N,  K::sitar, 1.00f, 0.80f,  0.0f, 1, 0.70f, 0.00f, 0.002f, 3.5f, 1.0f, 1.0f, 0.10f, 0.50f, 0.45f, 2.0f, 1.0f },
};

// rules.md "More strings and an instrument panel": the instruments, as the
// panel lists them. Every finished sound is one of these, by name.
struct InstrumentInfo { const char* name; InstrumentGroup group; };
const InstrumentInfo instrumentTable[] = {
    { "Strings",          InstrumentGroup::bowed },
    { "Viola Section",    InstrumentGroup::bowed },
    { "Cello Section",    InstrumentGroup::bowed },
    { "Solo Cello",       InstrumentGroup::bowed },
    { "Cello Drone",      InstrumentGroup::bowed },
    { "Solo Violin",      InstrumentGroup::bowed },
    { "Violin + Air",     InstrumentGroup::bowed },
    { "Erhu",             InstrumentGroup::bowed },
    { "Bowed Psaltery",   InstrumentGroup::bowed },
    { "Harp",             InstrumentGroup::plucked },
    { "Dan Tranh",        InstrumentGroup::plucked },
    { "Medieval Lyre",    InstrumentGroup::plucked },
    { "Hungarian Zither", InstrumentGroup::plucked },
    { "Biwa",             InstrumentGroup::plucked },
    { "Sitar",            InstrumentGroup::plucked },
    { "Piano",            InstrumentGroup::keys },
    { "Glass Bells",      InstrumentGroup::keys },
    { "Warm Pad",         InstrumentGroup::synth },
    { "Glass Pad",        InstrumentGroup::synth },
    { "Deep Pad",         InstrumentGroup::synth },
    { "Sub Hum",          InstrumentGroup::synth },
    { "Soft Pluck",       InstrumentGroup::synth },
    { "Soft Lead",        InstrumentGroup::synth },
};
static_assert (std::size (instrumentTable) <= 64, "InstrumentMask holds 64");

struct List { const SoundPreset* items; int count; };

List listFor (int layer)
{
    switch (layer)
    {
        case droneLayer:  return { droneSounds, (int) std::size (droneSounds) };
        case arpLayer:    return { arpSounds, (int) std::size (arpSounds) };
        case melodyLayer: return { melodySounds, (int) std::size (melodySounds) };
        case chordsLayer:
        default:          return { chordSounds, (int) std::size (chordSounds) };
    }
}

float offset (float knob) { return (std::clamp (knob, 0.0f, 1.0f) - 0.5f) * 2.0f; }
float clamp01 (float v) { return std::clamp (v, 0.0f, 1.0f); }
} // namespace

int numPresets (int layer) { return listFor (layer).count; }

const SoundPreset& preset (int layer, int index)
{
    const auto list = listFor (layer);
    return list.items[std::clamp (index, 0, list.count - 1)];
}

SoundSettings resolve (int layer, int presetIndex, const Knobs& k)
{
    const auto& p = preset (layer, presetIndex);
    SoundSettings s;
    s.sample = p.sample;
    s.synth = p.synth;
    const bool hasSample = p.sample != noSample, hasSynth = p.synth != SynthKind::none;
    if (hasSample && hasSynth)
    {
        const float b = clamp01 (p.blend + offset (k.blend));
        s.sampleMix = 1.0f - b;
        s.synthMix = b;
    }
    else
    {
        s.sampleMix = hasSample ? 1.0f : 0.0f;
        s.synthMix = hasSynth ? 1.0f : 0.0f;
    }

    s.shape = clamp01 (p.shape + offset (k.shape));
    s.detune = p.detune;
    s.unison = std::clamp (p.unison, 1, 7);
    s.tone = clamp01 (p.tone + offset (k.tone) * 0.5f);
    s.sampleDarken = std::max (0.0f, -offset (k.tone));
    s.air = clamp01 (p.air + offset (k.air) * 0.6f);
    s.attack = std::max (0.002f, p.attack * std::exp2 (offset (k.attack) * 3.0f));
    s.decay = p.decay;
    s.sustain = p.sustain;
    s.release = std::max (0.02f, p.release * std::exp2 (offset (k.release) * 3.0f));
    s.movement = clamp01 (p.movement + offset (k.movement));
    s.width = clamp01 (p.width + offset (k.width));
    s.send = clamp01 (p.send + offset (k.space));
    s.ratio = p.ratio;
    s.gain = p.gain;
    s.octave = std::clamp (k.octave, -2, 2);
    return s;
}

bool diceCanPick (int layer, int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= numPresets (layer)) return false;
    return std::strcmp (preset (layer, presetIndex).name, "Blank Synth") != 0;
}

int numInstruments() { return (int) std::size (instrumentTable); }

const char* instrumentName (int instrument)
{
    return instrument >= 0 && instrument < numInstruments() ? instrumentTable[instrument].name : "";
}

InstrumentGroup instrumentGroup (int instrument)
{
    return instrument >= 0 && instrument < numInstruments() ? instrumentTable[instrument].group : InstrumentGroup::synth;
}

const char* groupName (InstrumentGroup g)
{
    switch (g)
    {
        case InstrumentGroup::bowed:   return "Bowed strings";
        case InstrumentGroup::plucked: return "Plucked strings";
        case InstrumentGroup::keys:    return "Keys and bells";
        case InstrumentGroup::synth:
        default:                       return "Synth sounds";
    }
}

int instrumentOf (int layer, int presetIndex)
{
    if (! diceCanPick (layer, presetIndex)) return -1;
    const char* name = preset (layer, presetIndex).name;
    for (int i = 0; i < numInstruments(); ++i)
        if (std::strcmp (instrumentTable[i].name, name) == 0) return i;
    return -1;
}

int presetOf (int layer, int instrument)
{
    for (int p = 0; p < numPresets (layer); ++p)
        if (instrumentOf (layer, p) == instrument && instrument >= 0) return p;
    return -1;
}

bool isOn (InstrumentMask on, int instrument)
{
    return instrument >= 0 && instrument < 64 && ((on >> instrument) & 1u) != 0;
}

int rollSound (int layer, int current, uint32_t seed, InstrumentMask on)
{
    int candidates[64];
    int n = 0;
    for (int p = 0; p < numPresets (layer) && n < 64; ++p)
        if (p != current && diceCanPick (layer, p) && isOn (on, instrumentOf (layer, p))) candidates[n++] = p;
    if (n == 0) return current;
    Rng r (mixSeed (seed, 0x534f554e44ull, (uint64_t) layer));   // "SOUND"
    return candidates[r.below (n)];
}
} // namespace sub
