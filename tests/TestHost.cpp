// SublyteTestHost: the automated checks.
//
//   SublyteTestHost --test <Sublyte.vst3 | .component>   engine tests, then the built plugin loaded like a DAW
//   SublyteTestHost --engine-test                       engine tests only
//   SublyteTestHost --midi-test                         the dice, MIDI control and MIDI learn only (fast)
//   SublyteTestHost --bench                             CPU use, all layers playing
//   SublyteTestHost --snapshot <dir>                    UI pictures
//   SublyteTestHost --demo <dir>                        WAV demos for listening
//
// Exit code = number of failed checks.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../src/engine/Engine.h"
#include "../src/engine/Rng.h"
#include "../src/engine/Theory.h"
#include "../src/engine/Sounds.h"
#include "../src/plugin/Parameters.h"
#include "../src/plugin/PluginEditor.h"
#include "../src/plugin/PluginProcessor.h"
#include "../src/plugin/QuickControls.h"
#include "../src/plugin/SampleBank.h"

#include <iostream>
#include <map>

using namespace juce;

namespace
{
int failures = 0, passes = 0;

void check (bool ok, const String& name, const String& detail = {})
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << name;
    if (detail.isNotEmpty()) std::cout << "  (" << detail << ")";
    std::cout << "\n";
    (ok ? passes : failures)++;
}

void section (const String& name) { std::cout << "\n== " << name << "\n"; }

// ---------------------------------------------------------------------------
// measuring
double rmsDb (const float* x, int n)
{
    double s = 0.0;
    for (int i = 0; i < n; ++i) s += (double) x[i] * x[i];
    return n > 0 ? 10.0 * std::log10 (s / n + 1.0e-20) : -200.0;
}

double rmsDb (const std::vector<float>& x, double sr, double from, double to)
{
    const int a = juce::jlimit (0, (int) x.size(), (int) (from * sr));
    const int b = juce::jlimit (a, (int) x.size(), (int) (to * sr));
    return rmsDb (x.data() + a, b - a);
}

bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}

float peakOf (const std::vector<float>& x)
{
    float p = 0.0f;
    for (float v : x) p = std::max (p, std::abs (v));
    return p;
}

// Power at one frequency (Goertzel), in dB.
double toneDb (const std::vector<float>& x, double sr, double from, double to, double hz)
{
    const int a = (int) (from * sr), b = juce::jmin ((int) x.size(), (int) (to * sr));
    const double w = 2.0 * MathConstants<double>::pi * hz / sr, c = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    for (int i = a; i < b; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (2.0 * MathConstants<double>::pi * (i - a) / (b - a));
        const double s0 = x[(size_t) i] * win + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double power = s1 * s1 + s2 * s2 - c * s1 * s2;
    const double n = b - a;   // in double: an int n * n overflows past 46340 samples
    return 10.0 * std::log10 (power / (n * n) + 1.0e-20);
}

// YIN pitch near an expected frequency; 0 if none.
double pitchHz (const std::vector<float>& x, double sr, double from, double expectedHz)
{
    const double period = sr / expectedHz;
    const int tauMax = (int) std::ceil (period * 1.6), tauMin = juce::jmax (2, (int) (period / 1.6));
    const int w = juce::jmax (2048, tauMax * 2), start = (int) (from * sr);
    if (start + w + tauMax >= (int) x.size()) return 0.0;
    std::vector<double> d ((size_t) tauMax + 2, 0.0), cm ((size_t) tauMax + 2, 1.0);
    for (int tau = 1; tau <= tauMax + 1; ++tau)
    {
        double s = 0.0;
        for (int j = 0; j < w; ++j)
        {
            const double diff = x[(size_t) (start + j)] - x[(size_t) (start + j + tau)];
            s += diff * diff;
        }
        d[(size_t) tau] = s;
    }
    double run = 0.0;
    for (int tau = 1; tau <= tauMax + 1; ++tau)
    {
        run += d[(size_t) tau];
        cm[(size_t) tau] = run > 0.0 ? d[(size_t) tau] * tau / run : 1.0;
    }
    int best = tauMin;
    for (int tau = tauMin; tau <= tauMax; ++tau)
        if (cm[(size_t) tau] < cm[(size_t) best]) best = tau;
    double t = best;
    const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
    if (const double den = a - 2.0 * b + c; std::abs (den) > 1.0e-12) t += 0.5 * (a - c) / den;
    return sr / t;
}

// The strongest partial from an octave below to three above the expected note.
// For inharmonic sounds (FM bells) whose period YIN cannot find: what a
// listener hears as the pitch is the loudest partial.
double peakHz (const std::vector<float>& x, double sr, double from, double to, double expectedHz)
{
    double best = 0.0, bestDb = -1.0e9;
    for (int c = -1200; c <= 3600; c += 2)
    {
        const double hz = expectedHz * std::pow (2.0, c / 1200.0);
        if (const double db = toneDb (x, sr, from, to, hz); db > bestDb) { bestDb = db; best = hz; }
    }
    return best;
}

double cents (double hz, double note) { return 1200.0 * std::log2 (hz / (440.0 * std::pow (2.0, (note - 69.0) / 12.0))); }

// ---------------------------------------------------------------------------
// the engine, driven directly
struct Rig
{
    double sr = 48000.0;
    int block = 512;
    sub::Engine engine;
    sub::EngineParams params;
    sub::Loop loop;
    sub::Transport transport;
    std::vector<float> L, R;

    Rig()
    {
        engine.prepare (sr, block);
        engine.setSamples (&SampleBank::get());
        loop = sub::roll (loop, 1);
        transport.bpm = 120.0;
    }

    // Renders `seconds`, advancing the transport if it is playing. Calls
    // `perBlock` after every block (for watching voices).
    void render (double seconds, const std::vector<sub::MidiNote>& midi = {}, std::function<void()> perBlock = {})
    {
        const int total = (int) std::lround (seconds * sr);
        L.assign ((size_t) total, 0.0f);
        R.assign ((size_t) total, 0.0f);
        std::vector<sub::MidiNote> chunk;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = juce::jmin (block, total - pos);
            chunk.clear();
            for (auto m : midi)
                if (m.offset >= pos && m.offset < pos + n) { m.offset -= pos; chunk.push_back (m); }
            engine.setParams (params);
            engine.setLoop (loop);
            engine.process (L.data() + pos, R.data() + pos, n, transport, chunk.data(), (int) chunk.size());
            if (transport.playing) transport.ppq += n * transport.bpm / 60.0 / sr;
            if (perBlock) perBlock();
        }
    }

    void only (int layer)
    {
        for (int l = 0; l < sub::numLayers; ++l) params.layers[l].on = l == layer;
    }
};

// One voice, on its own.
std::vector<float> renderVoice (const sub::SoundSettings& s, int note, double seconds, double sr = 48000.0)
{
    auto v = std::make_unique<sub::Voice>();
    v->prepare ((float) sr);
    v->start (note, 0.8f, &s, &SampleBank::get(), 99);
    std::vector<float> L ((size_t) (seconds * sr), 0.0f), R (L.size(), 0.0f);
    v->render (L.data(), R.data(), (int) L.size());
    for (size_t i = 0; i < L.size(); ++i) L[i] = 0.5f * (L[i] + R[i]);
    return L;
}

// A sound by its name, on a layer (-1: not on that layer). New sounds join the
// end of the lists, so tests look them up rather than counting.
int presetNamed (int layer, const char* name)
{
    for (int p = 0; p < sub::numPresets (layer); ++p)
        if (String (sub::preset (layer, p).name) == name) return p;
    return -1;
}

int instrumentNamed (const char* name)
{
    for (int i = 0; i < sub::numInstruments(); ++i)
        if (String (sub::instrumentName (i)) == name) return i;
    return -1;
}

uint64_t planHash (const sub::PassPlan& p)
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h] (int64_t v) { h = (h ^ (uint64_t) v) * 1099511628211ull; };
    for (int i = 0; i < p.count; ++i)
    {
        const auto& e = p.events[(size_t) i];
        mix (std::llround (e.start * 960.0));
        mix (std::llround (e.end * 960.0));
        mix (e.layer);
        mix (e.note);
    }
    return h;
}

// ---------------------------------------------------------------------------
void testGenerator()
{
    section ("Chord loops (the dice)");

    // CLAUDE.md invariant 2: the same roll gives the same loop on every machine.
    // These strings were recorded on Windows; CI checks them on macOS.
    sub::Loop base;
    base.mood = 0; base.key = 2; base.numChords = 4; base.barsPerChord = 2;
    const auto rolled = sub::roll (base, 12345);
    StringArray names;
    for (auto& c : rolled.chords) names.add (sub::chordName (rolled, c));
    const String goldenChords = "Em7 A Gmaj7 Bm Dadd9 Asus2 D Gadd9";
    check (names.joinIntoString (" ") == goldenChords, "seed 12345 rolls the recorded chords", names.joinIntoString (" "));

    auto plan = std::make_unique<sub::PassPlan>();
    sub::buildPass (rolled, { 1, 0.5f, 4.0 }, 5, *plan);
    const String goldenPlan = "36dcadd39e6f8da0";
    check (String::toHexString ((int64) planHash (*plan)) == goldenPlan, "pass 5 plays the recorded notes",
           String::toHexString ((int64) planHash (*plan)) + ", " + String (plan->count) + " notes");

    int badDim = 0, repeats = 0, outOfScale = 0, tonicStarts = 0, total = 0;
    for (int m = 0; m < sub::numMoods; ++m)
        for (int n = sub::minChords; n <= sub::maxChords; ++n)
            for (uint32_t seed = 1; seed <= 60; ++seed)
            {
                sub::Loop l;
                l.mood = m; l.key = (int) (seed % 12); l.numChords = n;
                l = sub::roll (l, seed);
                ++total;
                tonicStarts += l.chords[0].degree == 0 ? 1 : 0;
                for (int i = 0; i < n; ++i)
                {
                    if (sub::isDiminished (l, l.chords[(size_t) i].degree)) ++badDim;
                    if (l.chords[(size_t) i].degree == l.chords[(size_t) ((i + 1) % n)].degree) ++repeats;
                    int tones[5];
                    const int nt = sub::chordTones (l, l.chords[(size_t) i], tones);
                    for (int t = 0; t < nt; ++t)
                        if (! sub::inScale (l, (l.key + tones[t]) % 12)) ++outOfScale;
                }
            }
    check (badDim == 0, "the dice never pick a diminished chord", String (badDim));
    check (repeats == 0, "no chord follows itself, including last to first", String (repeats));
    check (outOfScale == 0, "every chord note is in the mood's scale", String (outOfScale));
    const double tonicShare = (double) tonicStarts / total;
    check (tonicShare > 0.55 && tonicShare < 0.85, "most loops start on the home chord", String (tonicShare, 2));

    // the chord menu offers only chords of the scale
    sub::Chord choices[64];
    const int nc = sub::chordChoices (rolled, choices, 64);
    bool menuOk = nc >= 12;
    for (int i = 0; i < nc; ++i) menuOk = menuOk && ! sub::isDiminished (rolled, choices[i].degree);
    check (menuOk, "the chord menu lists the scale's chords", String (nc) + " choices");
}

void testPlans()
{
    section ("What each pass plays");
    auto plan = std::make_unique<sub::PassPlan>();
    auto other = std::make_unique<sub::PassPlan>();

    int problems = 0;
    String firstProblem;
    auto problem = [&] (const String& s) { if (problems++ == 0) firstProblem = s; };
    for (int m = 0; m < sub::numMoods; ++m)
        for (int rate = 0; rate < 3; ++rate)
            for (float density : { 0.0f, 0.5f, 1.0f })
            for (uint32_t seed = 1; seed <= 6; ++seed)
            {
                sub::Loop l;
                l.mood = m; l.key = (int) (seed * 5 % 12); l.numChords = 2 + (int) seed; l.barsPerChord = seed % 2 ? 2 : 4;
                l = sub::roll (l, seed);
                sub::PlanSettings settings { rate, 0.7f, 4.0 };
                settings.density = density;
                for (int64_t pass = 0; pass < 4; ++pass)
                {
                    sub::buildPass (l, settings, pass, *plan);
                    if (plan->count >= sub::PassPlan::capacity) problem ("plan full");
                    const double chordLen = l.barsPerChord * 4.0;
                    for (int i = 0; i < plan->count; ++i)
                    {
                        const auto& e = plan->events[(size_t) i];
                        if (e.start < 0.0 || e.start >= plan->length || e.end <= e.start) problem ("timing");
                        const auto& chord = l.chords[(size_t) juce::jlimit (0, l.numChords - 1, (int) (e.start / chordLen))];
                        int tones[5];
                        const int nt = sub::chordTones (l, chord, tones);
                        bool chordTone = false;
                        for (int t = 0; t < nt; ++t) chordTone = chordTone || (l.key + tones[t]) % 12 == e.note % 12;
                        if ((e.layer == sub::chordsLayer || e.layer == sub::arpLayer) && ! chordTone)
                            problem ("non-chord tone in layer " + String (e.layer));
                        if (e.layer == sub::melodyLayer && ! sub::inScale (l, e.note % 12)) problem ("melody off the scale");
                        if (e.layer == sub::droneLayer && e.note % 12 != l.key) problem ("drone off the key");
                    }
                }
            }
    check (problems == 0, "every note is in the right place: chord tones, the scale, the key (at every density)",
           String (problems) + " " + firstProblem);

    sub::Loop l = sub::roll (sub::Loop {}, 77);
    sub::buildPass (l, { 1, 0.0f, 4.0 }, 0, *plan);
    sub::buildPass (l, { 1, 0.0f, 4.0 }, 7, *other);
    check (planHash (*plan) == planHash (*other), "with variation at 0, every pass is the same");
    int differing = 0;
    sub::buildPass (l, { 1, 1.0f, 4.0 }, 0, *plan);
    for (int p = 1; p < 8; ++p)
    {
        sub::buildPass (l, { 1, 1.0f, 4.0 }, p, *other);
        differing += planHash (*plan) != planHash (*other) ? 1 : 0;
    }
    check (differing >= 4, "with variation up, passes differ", String (differing) + " of 7");
    bool sameChords = true;
    for (int p = 0; p < 8; ++p)
    {
        sub::buildPass (l, { 1, 1.0f, 4.0 }, p, *other);
        for (int i = 0; i < other->count; ++i)
        {
            const auto& e = other->events[(size_t) i];
            if (e.layer != sub::chordsLayer) continue;
            const auto& chord = l.chords[(size_t) (int) (e.start / (l.barsPerChord * 4.0))];
            int tones[5];
            const int nt = sub::chordTones (l, chord, tones);
            bool ok = false;
            for (int t = 0; t < nt; ++t) ok = ok || (l.key + tones[t]) % 12 == e.note % 12;
            sameChords = sameChords && ok;
        }
    }
    check (sameChords, "variation never changes the chords (rules.md Variation)");
}

void testSamples()
{
    section ("Recordings");
    // the first Sublyte in a DAW decodes them all when it is first prepared
    const double loadStart = Time::getMillisecondCounterHiRes();
    const auto& set = SampleBank::get();
    std::cout << "  decoding the recordings took " << roundToInt (Time::getMillisecondCounterHiRes() - loadStart) << " ms\n";
    check (! SampleBank::report().contains ("problem"), "the built-in sample set loads", SampleBank::report());
    for (int i = 0; i < sub::numSampleInstruments; ++i)
    {
        // the medieval lyre is a small instrument: 10 strings, one left out of tune
        const size_t least = i == sub::lyreSample ? 8 : 10;
        check (set.zones[i].size() >= least, String ("instrument has its notes: ") + sub::sampleInstrumentId (i),
               String ((int) set.zones[i].size()) + " notes");
    }

    // Each recording plays in tune, including notes between recordings.
    struct Case { int layer, preset; std::vector<int> notes; };
    const Case cases[] = { { sub::chordsLayer, 0, { 43, 50, 57, 64, 71, 78 } },   // string section
                           { sub::melodyLayer, 0, { 58, 65, 72, 79 } },          // solo violin
                           { sub::arpLayer, 0, { 50, 62, 74 } },                 // harp
                           { sub::arpLayer, 1, { 48, 62, 75 } },                 // piano
                           // rules.md "More strings and an instrument panel": within each one's range
                           { sub::chordsLayer, presetNamed (sub::chordsLayer, "Viola Section"), { 50, 57, 64, 71, 78 } },
                           { sub::chordsLayer, presetNamed (sub::chordsLayer, "Cello Section"), { 38, 45, 52, 59, 66, 73 } },
                           { sub::droneLayer, presetNamed (sub::droneLayer, "Solo Cello"), { 38, 45, 52, 59, 66, 76 } },
                           { sub::melodyLayer, presetNamed (sub::melodyLayer, "Erhu"), { 63, 69, 75, 80 } },
                           { sub::arpLayer, presetNamed (sub::arpLayer, "Dan Tranh"), { 48, 55, 62, 70, 77 } },
                           { sub::melodyLayer, presetNamed (sub::melodyLayer, "Bowed Psaltery"), { 71, 78, 85 } },
                           { sub::arpLayer, presetNamed (sub::arpLayer, "Medieval Lyre"), { 65, 72, 79 } },
                           { sub::arpLayer, presetNamed (sub::arpLayer, "Hungarian Zither"), { 68, 75, 82, 90 } } };
    for (auto& c : cases)
    {
        if (c.preset < 0) { check (false, "a sound the tests expect is missing"); continue; }
        auto s = sub::resolve (c.layer, c.preset, {});
        s.sampleMix = 1.0f; s.synthMix = 0.0f; s.movement = 0.0f;
        double worst = 0.0;
        String detail;
        for (int note : c.notes)
        {
            const auto x = renderVoice (s, note, 1.6);
            const double hz = pitchHz (x, 48000.0, 0.45, 440.0 * std::pow (2.0, (note - 69) / 12.0));
            const double off = hz > 0.0 ? cents (hz, note) : 999.0;
            if (std::abs (off) > std::abs (worst)) worst = off;
            detail << note << ":" << String (off, 0) << " ";
        }
        check (std::abs (worst) < 20.0, String ("in tune: ") + sub::preset (c.layer, c.preset).name + " recording",
               detail.trim() + " cents");
    }

    // A held note loops without a click and without fading: every bowed recording.
    struct Held { int layer; const char* name; int sample, note; };
    const Held held[] = { { sub::chordsLayer, "Strings", sub::stringsSample, 62 },
                          { sub::chordsLayer, "Viola Section", sub::violasSample, 62 },
                          { sub::chordsLayer, "Cello Section", sub::cellosSample, 50 },
                          { sub::droneLayer, "Solo Cello", sub::celloSample, 48 },
                          { sub::melodyLayer, "Erhu", sub::erhuSample, 70 },
                          { sub::melodyLayer, "Bowed Psaltery", sub::psalterySample, 78 } };
    for (auto& h : held)
    {
        const int preset = presetNamed (h.layer, h.name);
        if (preset < 0) { check (false, String ("a sound the tests expect is missing: ") + h.name); continue; }
        auto s = sub::resolve (h.layer, preset, {});
        s.sampleMix = 1.0f; s.synthMix = 0.0f; s.movement = 0.0f;
        // The recording swells as it is bowed, so compare whole loop lengths.
        const auto x = renderVoice (s, h.note, 14.0);
        const auto* zone = set.zoneFor (h.sample, (float) h.note);
        const double loopSeconds = zone != nullptr ? (double) (zone->loopEnd - zone->loopStart) / zone->sampleRate : 1.0;
        const double span = loopSeconds * std::floor (4.0 / loopSeconds);
        const double early = rmsDb (x, 48000.0, 1.5, 1.5 + span), late = rmsDb (x, 48000.0, 13.5 - span, 13.5);
        check (std::abs (early - late) < 1.0, String ("a held recording keeps its level through the loop: ") + h.name,
               String (early, 1) + " dB then " + String (late, 1) + " dB, over " + String (span, 1) + " s each");
        double diffSum = 0.0, maxDiff = 0.0;
        const int a = 48000, b = 48000 * 14 - 1;
        for (int i = a; i < b; ++i)
        {
            const double d = std::abs (x[(size_t) i] - x[(size_t) i - 1]);
            diffSum += d * d;
            maxDiff = std::max (maxDiff, d);
        }
        const double ratio = maxDiff / std::sqrt (diffSum / (b - a));
        check (ratio < 10.0, String ("no clicks where a recording loops: ") + h.name, "largest step " + String (ratio, 1) + "x the usual");
    }
}

void testSynths()
{
    section ("Synth sounds");
    struct Case { int layer, preset, note; double tolerance; bool inharmonic; };
    const Case cases[] = { { sub::chordsLayer, 5, 57, 8.0, false },     // blank synth (saw)
                           { sub::arpLayer, 4, 64, 12.0, false },       // soft pluck
                           { sub::arpLayer, 2, 64, 35.0, false },       // biwa: the sawari bends it a little
                           { sub::arpLayer, 3, 72, 5.0, true },         // glass bells
                           // the sitar: its broad bridge bends it like the biwa's
                           { sub::arpLayer, presetNamed (sub::arpLayer, "Sitar"), 64, 35.0, false },
                           { sub::melodyLayer, presetNamed (sub::melodyLayer, "Sitar"), 69, 35.0, false } };
    for (auto& c : cases)
    {
        auto s = sub::resolve (c.layer, c.preset, {});
        s.sampleMix = 0.0f; s.synthMix = 1.0f; s.movement = 0.0f; s.air = 0.0f;
        const auto x = renderVoice (s, c.note, 1.2);
        const double expected = 440.0 * std::pow (2.0, (c.note - 69) / 12.0);
        const double hz = c.inharmonic ? peakHz (x, 48000.0, 0.1, 1.1, expected)
                                       : pitchHz (x, 48000.0, 0.25, expected);
        const double off = hz > 0.0 ? cents (hz, c.note) : 999.0;
        check (std::abs (off) < c.tolerance, String ("in tune: ") + sub::preset (c.layer, c.preset).name + " synth",
               String (off, 1) + " cents");
    }

    // Every sound plays, at a sensible level; a recording and its synth partner
    // are within reach of each other, so the Real / Synth knob is not a volume jump.
    const int notes[sub::numLayers] = { 60, 48, 72, 74 };
    int silent = 0, loud = 0;
    String levels, quiet;
    for (int l = 0; l < sub::numLayers; ++l)
        for (int p = 0; p < sub::numPresets (l); ++p)
        {
            const auto s = sub::resolve (l, p, {});
            const auto x = renderVoice (s, notes[l], 1.5);
            const double db = rmsDb (x, 48000.0, 0.0, 1.5);
            if (db < -40.0 || ! allFinite (x)) { ++silent; quiet << sub::preset (l, p).name << " "; }
            if (peakOf (x) > 1.0f) ++loud;
            const auto& pr = sub::preset (l, p);
            if (pr.sample != sub::noSample && pr.synth != sub::SynthKind::none)
            {
                auto sOnly = s, yOnly = s;
                sOnly.sampleMix = 1.0f; sOnly.synthMix = 0.0f;
                yOnly.sampleMix = 0.0f; yOnly.synthMix = 1.0f;
                const double ds = rmsDb (renderVoice (sOnly, notes[l], 1.5), 48000.0, 0.0, 1.5);
                const double dy = rmsDb (renderVoice (yOnly, notes[l], 1.5), 48000.0, 0.0, 1.5);
                levels << pr.name << " " << String (ds - dy, 1) << " dB; ";
                check (std::abs (ds - dy) < 10.0, String ("recording and synth are close in level: ") + pr.name,
                       "recording " + String (ds, 1) + ", synth " + String (dy, 1) + " dB");
            }
        }
    std::cout << "  recording minus synth, for balancing: " << levels << "\n";
    check (silent == 0, "every sound makes sound", quiet);
    check (loud == 0, "no single note clips");
}

void testEngine()
{
    section ("The loop playing");

    {
        auto rig = std::make_unique<Rig>();
        rig->transport.playing = true;
        rig->render (30.0);
        const double db = rmsDb (rig->L, rig->sr, 0.0, 30.0);
        check (db > -35.0 && db < -8.0, "the loop plays at a sensible level", String (db, 1) + " dB RMS");
        check (allFinite (rig->L) && allFinite (rig->R), "no broken numbers in the output");
        check (peakOf (rig->L) <= 1.0f && peakOf (rig->R) <= 1.0f, "never above full scale",
               String (peakOf (rig->L), 3));

        rig->transport.playing = false;
        rig->render (22.0);
        check (rmsDb (rig->L, rig->sr, 20.0, 22.0) < -90.0, "stop: everything fades to silence",
               String (rmsDb (rig->L, rig->sr, 20.0, 22.0), 1) + " dB");
        check (rig->engine.activeVoiceCount() == 0, "stop: no notes left hanging", String (rig->engine.activeVoiceCount()));
    }

    // Each layer on its own makes sound.
    for (int l = 0; l < sub::numLayers; ++l)
    {
        auto rig = std::make_unique<Rig>();
        rig->only (l);
        rig->transport.playing = true;
        rig->render (12.0);
        const double db = rmsDb (rig->L, rig->sr, 0.0, 12.0);
        check (db > -50.0, String ("layer plays on its own: ") + sub::layerName (l), String (db, 1) + " dB");
    }

    // rules.md "In a DAW": the chords change on the DAW's beat, at its tempo.
    for (double bpm : { 120.0, 60.0 })
    {
        auto rig = std::make_unique<Rig>();
        rig->only (sub::chordsLayer);
        rig->params.layers[sub::chordsLayer].preset = 5;          // blank synth: clean, fast
        rig->params.layers[sub::chordsLayer].knobs.release = 0.0f;
        rig->params.layers[sub::chordsLayer].knobs.attack = 0.0f;
        rig->params.space = 0.0f;
        rig->transport.bpm = bpm;
        rig->transport.playing = true;
        rig->render (11.0);
        int tones[5];
        sub::chordTones (rig->loop, rig->loop.chords[1], tones);
        const int bass = 43 + ((rig->loop.key + tones[0]) % 12 - 7 + 12) % 12;
        const double hz = 440.0 * std::pow (2.0, (bass - 69) / 12.0);
        const double change = 8.0 * 60.0 / bpm;   // 2 bars of 4/4
        const double before = toneDb (rig->L, rig->sr, change - 0.7, change - 0.1, hz);
        const double after = toneDb (rig->L, rig->sr, change + 0.3, change + 0.9, hz);
        check (after - before > 12.0, "the second chord arrives on the beat at " + String (bpm, 0) + " BPM",
               String (after - before, 1) + " dB rise at " + String (change, 1) + " s");
        if (bpm == 60.0)
        {
            const double early = toneDb (rig->L, rig->sr, 4.3, 4.9, hz) - toneDb (rig->L, rig->sr, 3.4, 4.0, hz);
            check (early < 6.0, "... and not at the 120 BPM time", String (early, 1) + " dB");
        }
    }

    // A DAW that starts mid-loop hears the chord that belongs there at once.
    {
        auto rig = std::make_unique<Rig>();
        rig->only (sub::chordsLayer);
        rig->params.layers[sub::chordsLayer].preset = 5;
        rig->params.layers[sub::chordsLayer].knobs.attack = 0.0f;
        rig->params.space = 0.0f;
        rig->transport.playing = true;
        rig->transport.ppq = 8.0 * 1.5;   // the middle of chord 2
        rig->render (1.0);
        int t1[5], t0[5];
        sub::chordTones (rig->loop, rig->loop.chords[1], t1);
        sub::chordTones (rig->loop, rig->loop.chords[0], t0);
        auto bassHz = [&rig] (int root) { return 440.0 * std::pow (2.0, (43 + ((rig->loop.key + root) % 12 - 7 + 12) % 12 - 69) / 12.0); };
        const double now = toneDb (rig->L, rig->sr, 0.1, 0.6, bassHz (t1[0]));
        const double wrong = toneDb (rig->L, rig->sr, 0.1, 0.6, bassHz (t0[0]));
        check (rmsDb (rig->L, rig->sr, 0.0, 0.3) > -50.0 && now - wrong > 12.0,
               "starting mid-loop plays the chord that belongs there", String (now - wrong, 1) + " dB");
    }

    // The drone holds across passes instead of restarting.
    {
        auto rig = std::make_unique<Rig>();
        rig->only (sub::droneLayer);
        rig->params.variation = 0.0f;
        rig->loop.numChords = 2;
        rig->loop.barsPerChord = 1;   // a 2-second pass at 120 BPM
        rig->transport.playing = true;
        int most = 0, least = 99;
        int blocks = 0;
        rig->render (9.0, {}, [&] { if (++blocks > 4) { const int v = rig->engine.activeVoiceCount(); most = std::max (most, v); least = std::min (least, v); } });
        check (most == 1 && least == 1, "the drone is one long note across passes", "voices " + String (least) + ".." + String (most));
    }

    // Notes from a MIDI keyboard play over the loop, and stop.
    {
        auto rig = std::make_unique<Rig>();
        std::vector<sub::MidiNote> midi { { 0, sub::MidiNote::noteOn, 60, 0.8f }, { 48000, sub::MidiNote::noteOff, 60, 0.0f } };
        rig->render (1.0, midi);
        check (rmsDb (rig->L, rig->sr, 0.2, 0.9) > -45.0, "a MIDI note plays with the loop stopped",
               String (rmsDb (rig->L, rig->sr, 0.2, 0.9), 1) + " dB");
        rig->render (25.0, { { 0, sub::MidiNote::noteOff, 60, 0.0f } });
        check (rig->engine.activeVoiceCount() == 0 && rmsDb (rig->L, rig->sr, 23.0, 25.0) < -90.0, "... and lets go");
    }

    // CLAUDE.md invariant 3: prepare() resets everything, so a second run is identical.
    {
        auto rig = std::make_unique<Rig>();
        rig->transport.playing = true;
        rig->render (8.0);
        const auto first = rig->L;
        rig->engine.prepare (rig->sr, rig->block);
        rig->transport.ppq = 0.0;
        rig->render (8.0);
        float diff = 0.0f;
        for (size_t i = 0; i < first.size(); ++i) diff = std::max (diff, std::abs (first[i] - rig->L[i]));
        check (diff == 0.0f, "a second run after prepare is identical", String (diff, 8));
    }

    // Changing a chord while playing is heard straight away.
    {
        auto rig = std::make_unique<Rig>();
        rig->only (sub::chordsLayer);
        rig->params.layers[sub::chordsLayer].preset = 5;
        rig->params.layers[sub::chordsLayer].knobs.attack = 0.0f;
        rig->params.layers[sub::chordsLayer].knobs.release = 0.0f;
        rig->params.space = 0.0f;
        rig->transport.playing = true;
        rig->render (1.0);
        sub::Chord choices[64];
        const int n = sub::chordChoices (rig->loop, choices, 64);
        sub::Chord swap = choices[0];
        for (int i = 0; i < n; ++i)
            if (choices[i].degree != rig->loop.chords[0].degree && choices[i].degree != rig->loop.chords[1].degree) { swap = choices[i]; break; }
        rig->loop.chords[0] = swap;
        rig->render (1.0);
        int tones[5];
        sub::chordTones (rig->loop, swap, tones);
        const double hz = 440.0 * std::pow (2.0, (43 + ((rig->loop.key + tones[0]) % 12 - 7 + 12) % 12 - 69) / 12.0);
        check (toneDb (rig->L, rig->sr, 0.3, 0.9, hz) > -60.0, "a changed chord is heard straight away",
               String (toneDb (rig->L, rig->sr, 0.3, 0.9, hz), 1) + " dB");
    }
}

// The loop (seed and every chord slot, including an edited one) survives a save.
void testSavedLoop()
{
    section ("Saving the loop");
    auto a = std::make_unique<SublyteProcessor>();
    a->rollDiceWithSeed (4242);
    sub::Chord choices[64];
    const int n = sub::chordChoices (a->currentLoop(), choices, 64);
    a->setChord (3, choices[n - 1]);
    MemoryBlock state;
    a->getStateInformation (state);
    auto b = std::make_unique<SublyteProcessor>();
    b->setStateInformation (state.getData(), (int) state.getSize());
    const auto la = a->currentLoop(), lb = b->currentLoop();
    StringArray na, nb;
    for (int i = 0; i < sub::maxChords; ++i)
    {
        na.add (sub::chordName (la, la.chords[(size_t) i]));
        nb.add (sub::chordName (lb, lb.chords[(size_t) i]));
    }
    check (la == lb, "a rolled and edited loop re-opens the same", na.joinIntoString (" ") + " / " + nb.joinIntoString (" "));
}

// rules.md "The dice roll the sounds too": locks, Back, never Blank Synth.
float plainOf (SublyteProcessor& p, const String& id) { return p.apvts.getRawParameterValue (id)->load(); }

void setPlainOf (SublyteProcessor& p, const String& id, float v)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

void testDice()
{
    section ("The dice and the sounds");

    // the picker itself
    int blank = 0, same = 0, unstable = 0, unreached = 0;
    for (int l = 0; l < sub::numLayers; ++l)
        for (int current = 0; current < sub::numPresets (l); ++current)
        {
            std::vector<int> seen ((size_t) sub::numPresets (l), 0);
            for (uint32_t seed = 1; seed <= 300; ++seed)
            {
                const int s = sub::rollSound (l, current, seed);
                if (! sub::diceCanPick (l, s)) ++blank;
                if (s == current) ++same;
                if (s != sub::rollSound (l, current, seed)) ++unstable;
                seen[(size_t) s]++;
            }
            for (int p = 0; p < sub::numPresets (l); ++p)
                if (p != current && sub::diceCanPick (l, p) && seen[(size_t) p] == 0) ++unreached;
        }
    check (blank == 0, "the dice never pick Blank Synth", String (blank));
    check (same == 0, "a rolled sound is always a different sound", String (same));
    check (unstable == 0 && unreached == 0, "the same roll picks the same sound, and every finished sound can come up",
           String (unstable) + " unstable, " + String (unreached) + " never picked");

    auto layerSounds = [] (SublyteProcessor& p)
    {
        StringArray s;
        for (int l = 0; l < sub::numLayers; ++l) s.add (String ((int) plainOf (p, ids::layerParam (l, "sound"))));
        return s.joinIntoString (",");
    };

    // a roll changes chords and unlocked sounds; a locked layer keeps its sound and tweaks
    {
        auto p = std::make_unique<SublyteProcessor>();
        p->setLocked (sub::arpLayer, true);
        setPlainOf (*p, ids::layerParam (sub::arpLayer, "tone"), 0.8f);
        setPlainOf (*p, ids::layerParam (sub::chordsLayer, "tone"), 0.9f);
        setPlainOf (*p, ids::layerParam (sub::chordsLayer, "octave"), 1.0f);
        const auto before = p->currentLoop();
        const auto arpSound = plainOf (*p, ids::layerParam (sub::arpLayer, "sound"));
        p->rollWithSeed (77);
        int changed = 0;
        for (int l : { sub::chordsLayer, sub::droneLayer, sub::melodyLayer })
            changed += plainOf (*p, ids::layerParam (l, "sound")) != 0.0f ? 1 : 0;   // all start on sound 0
        check (changed == 3, "a roll gives every unlocked layer a new sound", layerSounds (*p));
        check (p->currentLoop().chords != before.chords, "... and new chords");
        check (plainOf (*p, ids::layerParam (sub::arpLayer, "sound")) == arpSound
                   && std::abs (plainOf (*p, ids::layerParam (sub::arpLayer, "tone")) - 0.8f) < 1.0e-6f,
               "a locked layer keeps its sound and its fine-tuning");
        check (plainOf (*p, ids::layerParam (sub::chordsLayer, "tone")) == 0.5f
                   && plainOf (*p, ids::layerParam (sub::chordsLayer, "octave")) == 0.0f,
               "a rolled sound arrives as made (fine-tune back to the middle)");
    }

    // locked chords stay; Back undoes rolls exactly; everything locked = nothing happens
    {
        auto p = std::make_unique<SublyteProcessor>();
        setPlainOf (*p, ids::layerParam (sub::melodyLayer, "air"), 0.3f);
        const auto loop0 = p->currentLoop();
        const auto sounds0 = layerSounds (*p);
        p->rollWithSeed (5);
        const auto loop1 = p->currentLoop();
        p->setLocked (SublyteProcessor::chordsLock, true);
        p->rollWithSeed (6);
        check (p->currentLoop() == loop1 && layerSounds (*p) != sounds0, "locked chords stay while the sounds roll",
               layerSounds (*p));
        p->goBack();
        p->goBack();
        check (p->currentLoop() == loop0 && layerSounds (*p) == sounds0
                   && std::abs (plainOf (*p, ids::layerParam (sub::melodyLayer, "air")) - 0.3f) < 1.0e-6f
                   && ! p->canGoBack(),
               "Back undoes rolls: chords, sounds and fine-tuning as they were");

        for (int l = 0; l <= SublyteProcessor::chordsLock; ++l) p->setLocked (l, true);
        const auto sounds = layerSounds (*p);
        p->rollWithSeed (9);
        check (p->currentLoop() == loop0 && layerSounds (*p) == sounds && ! p->canGoBack(),
               "with everything locked, a roll changes nothing");

        p->setLocked (SublyteProcessor::chordsLock, false);
        for (uint32_t s = 100; s < 130; ++s) p->rollWithSeed (s);
        int steps = 0;
        while (p->canGoBack()) { p->goBack(); ++steps; }
        check (steps == SublyteProcessor::maxHistory, "Back remembers the last 20 rolls", String (steps));
    }

    // locks are saved with the project
    {
        auto a = std::make_unique<SublyteProcessor>();
        a->setLocked (sub::droneLayer, true);
        a->setLocked (SublyteProcessor::chordsLock, true);
        MemoryBlock state;
        a->getStateInformation (state);
        auto b = std::make_unique<SublyteProcessor>();
        b->setStateInformation (state.getData(), (int) state.getSize());
        String got;
        for (int l = 0; l <= SublyteProcessor::chordsLock; ++l) got << (b->isLocked (l) ? "1" : "0");
        check (got == "01001", "locks re-open with the project", got);
    }
}

// rules.md "More moods, mood knobs, a more atmospheric start".
std::vector<float> renderProcessor (SublyteProcessor& p, double seconds)
{
    p.releaseResources();
    p.prepareToPlay (48000.0, 512);
    p.setPlaying (true);
    AudioBuffer<float> buf (2, 512);
    MidiBuffer midi;
    std::vector<float> out;
    for (int i = 0; i < (int) (seconds * 48000.0 / 512); ++i)
    {
        buf.clear();
        p.processBlock (buf, midi);
        out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512);
    }
    return out;
}

void testMoods()
{
    section ("Moods, mood knobs and the starting sound");

    // Density, in the notes
    {
        auto plan = std::make_unique<sub::PassPlan>();
        const auto l = sub::roll (sub::Loop {}, 31);
        auto counts = [&] (float density, int* out)
        {
            for (int k = 0; k < sub::numLayers; ++k) out[k] = 0;
            int firstArpNotes = 0;
            sub::PlanSettings ps { 1, 0.5f, 4.0 };
            ps.density = density;
            for (int64_t pass = 0; pass < 8; ++pass)
            {
                sub::buildPass (l, ps, pass, *plan);
                for (int i = 0; i < plan->count; ++i)
                {
                    const auto& e = plan->events[(size_t) i];
                    out[e.layer]++;
                    const double chordLen = l.barsPerChord * 4.0;
                    if (e.layer == sub::arpLayer && std::abs (e.start / chordLen - std::round (e.start / chordLen)) < 1.0e-9) ++firstArpNotes;
                }
            }
            return firstArpNotes;
        };
        int thin[sub::numLayers], mid[sub::numLayers], full[sub::numLayers];
        const int thinFirsts = counts (0.0f, thin);
        counts (0.5f, mid);
        counts (1.0f, full);
        const double kept = (double) (thin[sub::arpLayer] + thin[sub::melodyLayer]) / (mid[sub::arpLayer] + mid[sub::melodyLayer]);
        check (kept > 0.2 && kept < 0.6 && thin[sub::chordsLayer] == mid[sub::chordsLayer] && thin[sub::droneLayer] == mid[sub::droneLayer],
               "Density down thins the arpeggio and melody, and leaves the chords and drone", String ((int) std::lround (kept * 100.0)) + "% of their notes kept");
        check (thinFirsts == 8 * l.numChords, "... but every chord still starts with its arpeggio note", String (thinFirsts));
        check (full[sub::chordsLayer] == mid[sub::chordsLayer] + 8 * l.numChords && full[sub::melodyLayer] > mid[sub::melodyLayer]
                   && full[sub::arpLayer] == mid[sub::arpLayer],
               "Density up adds an octave on every chord and thirds under the melody",
               String (mid[sub::chordsLayer]) + " -> " + String (full[sub::chordsLayer]) + " chord notes, "
                   + String (mid[sub::melodyLayer]) + " -> " + String (full[sub::melodyLayer]) + " melody notes");
        sub::PlanSettings ps { 1, 0.5f, 4.0 };
        ps.density = 0.2f;
        sub::buildPass (l, ps, 3, *plan);
        const auto h1 = planHash (*plan);
        sub::buildPass (l, ps, 6, *plan);
        sub::buildPass (l, ps, 3, *plan);
        check (planHash (*plan) == h1, "a thinned pass replays exactly");
    }

    // the other mood knobs, on the knobs they move
    {
        sub::Knobs k;
        k.tone = 0.9f; k.attack = 0.3f; k.release = 0.6f; k.movement = 0.2f;
        sub::EngineParams p;
        const auto same = sub::withMoodKnobs (k, p);
        check (same.tone == k.tone && same.attack == k.attack && same.release == k.release && same.movement == k.movement
                   && same.air == k.air && same.blend == k.blend,
               "mood knobs in the middle change nothing");
        p.brightness = 1.0f; p.softness = 0.1f; p.motion = 0.8f;
        const auto moved = sub::withMoodKnobs (k, p);
        check (moved.tone == 1.0f && std::abs (moved.attack - 0.0f) < 1.0e-6f && std::abs (moved.release - 0.2f) < 1.0e-6f
                   && std::abs (moved.movement - 0.5f) < 1.0e-6f && moved.width == k.width,
               "Brightness moves Tone, Softness Attack and Release, Motion Movement (kept in range)",
               String (moved.tone) + " " + String (moved.attack) + " " + String (moved.release) + " " + String (moved.movement));
    }

    // ... and in the sound: brighter has more high end, softer swells in slower
    {
        auto brightnessOf = [] (float brightness)
        {
            auto rig = std::make_unique<Rig>();
            rig->only (sub::chordsLayer);
            rig->params.brightness = brightness;
            rig->transport.playing = true;
            rig->render (4.0);
            // the slope of the wave against the wave: higher = more high end
            double d = 0.0, x = 0.0;
            for (size_t i = 48000; i < rig->L.size(); ++i)
            {
                const double diff = rig->L[i] - rig->L[i - 1];
                d += diff * diff;
                x += (double) rig->L[i] * rig->L[i];
            }
            return std::sqrt (d / juce::jmax (1.0e-20, x));
        };
        const double dark = brightnessOf (0.0f), bright = brightnessOf (1.0f);
        check (bright > dark * 1.3, "Brightness up makes the sound brighter", String (dark, 4) + " -> " + String (bright, 4));

        auto swellOf = [] (float softness)
        {
            auto rig = std::make_unique<Rig>();
            rig->only (sub::chordsLayer);
            rig->params.softness = softness;
            rig->transport.playing = true;
            rig->render (4.0);
            const int win = 480;
            double peak = -200.0;
            std::vector<double> env;
            for (size_t i = 0; i + (size_t) win <= rig->L.size(); i += (size_t) win)
            {
                env.push_back (rmsDb (rig->L.data() + i, win));
                peak = juce::jmax (peak, env.back());
            }
            for (size_t i = 0; i < env.size(); ++i)
                if (env[i] > peak - 6.0) return (double) i * win / 48000.0;
            return 99.0;
        };
        const double quick = swellOf (0.0f), soft = swellOf (1.0f);
        check (soft > quick * 1.5, "Softness up swells in more slowly", String (quick, 2) + " s -> " + String (soft, 2) + " s to half volume");
    }

    // the processor: the starting state, clicking a mood, the knobs reach the sound
    {
        auto p = std::make_unique<SublyteProcessor>();
        const auto& calm = sub::mood (0);
        check (plainOf (*p, ids::mood) == 0.0f && plainOf (*p, ids::tempo) == (float) calm.tempo
                   && std::abs (plainOf (*p, ids::space) - calm.space) < 1.0e-6f && std::abs (plainOf (*p, ids::spaceSize) - calm.size) < 1.0e-6f
                   && plainOf (*p, ids::arpRate) == 0.0f,
               "a new Sublyte starts as Calm sets it: tempo, Space, Size, a slow arpeggio",
               String (plainOf (*p, ids::tempo)) + " BPM, space " + String (plainOf (*p, ids::space)) + ", size " + String (plainOf (*p, ids::spaceSize)));
        bool knobsMiddle = true;
        for (auto* id : { &ids::brightness, &ids::softness, &ids::motion, &ids::density })
            knobsMiddle = knobsMiddle && plainOf (*p, *id) == 0.5f;
        check (knobsMiddle, "... with the mood knobs in the middle");

        const auto before = p->currentLoop();
        const int floating = 5;
        p->applyMood (floating);
        const auto& f = sub::mood (floating);
        check (p->currentLoop().mood == floating && plainOf (*p, ids::tempo) == (float) f.tempo
                   && std::abs (plainOf (*p, ids::space) - f.space) < 1.0e-6f && std::abs (plainOf (*p, ids::spaceSize) - f.size) < 1.0e-6f
                   && p->currentLoop().chords == before.chords,
               "clicking a mood sets its scale, tempo and space, and keeps the chords",
               String (sub::moodName (floating)) + ": " + String (plainOf (*p, ids::tempo)) + " BPM");
        setPlainOf (*p, ids::mood, 4.0f);
        check (p->currentLoop().mood == 4 && plainOf (*p, ids::tempo) == (float) f.tempo,
               "a DAW changing the mood changes only the mood");

        int names = 0;
        for (int m = 0; m < sub::numMoods; ++m) names += String (sub::moodName (m)).isNotEmpty() ? 1 : 0;
        check (sub::numMoods == 9 && String (sub::moodName (5)) == "Floating" && String (sub::moodName (8)) == "Glow",
               "nine moods, the new ones after the first five", String (names));

        auto q = std::make_unique<SublyteProcessor>();
        const auto base = renderProcessor (*q, 4.0);
        {
            // CLAUDE.md invariant 3: a second run after a fresh prepare plays the same
            const auto rerun = renderProcessor (*q, 4.0);
            float d = 0.0f;
            for (size_t i = 0; i < rerun.size(); ++i) d = std::max (d, std::abs (rerun[i] - base[i]));
            check (d < 1.0e-6f, "a second run after a fresh prepare plays the same", String (d, 8));
        }
        String unmoved;
        for (auto* id : { &ids::brightness, &ids::softness, &ids::motion, &ids::density })
        {
            setPlainOf (*q, *id, 0.0f);
            const auto x = renderProcessor (*q, 4.0);
            setPlainOf (*q, *id, 0.5f);
            float diff = 0.0f;
            for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, std::abs (x[i] - base[i]));
            if (diff < 1.0e-3f) unmoved << *id << " ";
        }
        check (unmoved.isEmpty(), "every mood knob reaches the sound", unmoved.isEmpty() ? String ("all four") : "not: " + unmoved);
        const auto again = renderProcessor (*q, 4.0);
        float diff = 0.0f;
        for (size_t i = 0; i < again.size(); ++i) diff = std::max (diff, std::abs (again[i] - base[i]));
        check (diff < 1.0e-6f, "... and back in the middle it sounds as before", String (diff, 8));
    }
}

// ---------------------------------------------------------------------------
// rules.md "MIDI control: SETTLED 2026-12-07"
File settingsDir;   // main() points SUBLYTE_SETTINGS_DIR here (CLAUDE.md invariant 4)

// A processor played block by block, as a DAW or the app plays it.
struct Player
{
    std::unique_ptr<SublyteProcessor> p = std::make_unique<SublyteProcessor>();
    AudioBuffer<float> buf { 2, 512 };
    MidiBuffer midi;
    std::vector<float> out;

    void start (bool playing = true)
    {
        p->releaseResources();
        p->prepareToPlay (48000.0, 512);
        p->setPlaying (playing);
    }
    void blocks (int count)
    {
        for (int i = 0; i < count; ++i)
        {
            buf.clear();
            p->processBlock (buf, midi);
            midi.clear();
            out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512);
        }
    }
    // one message, in a block of its own, then whatever the message thread does with it
    void send (const MidiMessage& m)
    {
        midi.addEvent (m, 0);
        blocks (1);
        p->handlePendingActions();
    }
    void press (int channel, int note)
    {
        send (MidiMessage::noteOn (channel, note, (uint8) 100));
        send (MidiMessage::noteOff (channel, note));
    }
    void cc (int channel, int number, int value) { send (MidiMessage::controllerEvent (channel, number, value)); }
    float value (const String& id) const { return p->apvts.getParameter (id)->getValue(); }
};

int firstDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
        if (a[i] != b[i]) return (int) i;
    return -1;
}

String soundsOf (SublyteProcessor& p)
{
    StringArray s;
    for (int l = 0; l < sub::numLayers; ++l) s.add (String ((int) plainOf (p, ids::layerParam (l, "sound"))));
    return s.joinIntoString (",");
}

String locksOf (SublyteProcessor& p)
{
    String got;
    for (int l = 0; l <= SublyteProcessor::chordsLock; ++l) got << (p.isLocked (l) ? "1" : "0");
    return got;
}

void testMidiControl()
{
    section ("MIDI control: Roll, Back, the locks and play / stop; MIDI learn");
    using Waiting = SublyteProcessor::Waiting;

    // the buttons and locks as parameters, after every 0.1.0 one (CLAUDE.md invariant 1)
    {
        auto p = std::make_unique<SublyteProcessor>();
        const auto& params = p->getParameters();
        StringArray expected { ids::roll, ids::back, ids::play, ids::loopLock }, tail;
        for (int l = 0; l < sub::numLayers; ++l) expected.add (ids::layerParam (l, "lock"));
        for (int i = params.size() - expected.size(); i < params.size(); ++i)
            if (auto* r = dynamic_cast<RangedAudioParameter*> (params[i])) tail.add (r->paramID);
        check (tail == expected, "Roll, Back, Play / stop and the locks are DAW parameters, added after the others",
               tail.joinIntoString (" "));
        setPlainOf (*p, ids::layerParam (sub::melodyLayer, "lock"), 1.0f);
        p->setLocked (SublyteProcessor::chordsLock, true);
        check (p->isLocked (sub::melodyLayer) && plainOf (*p, ids::loopLock) == 1.0f,
               "a lock the DAW moves is the lock on screen, and the other way round");
        check (p->midiMapFile().isAChildOf (settingsDir), "the tests' MIDI assignments stay out of the user's settings",
               p->midiMapFile().getFullPathName());
    }

    // the loop as a roll at the same seed leaves it when stopped
    auto rolledAtOnce = [] (uint32_t seed)
    {
        auto q = std::make_unique<SublyteProcessor>();
        q->rollWithSeed (seed);
        return q;
    };
    const auto at55 = rolledAtOnce (55), at66 = rolledAtOnce (66);

    // at Calm's 64 BPM a 4/4 bar is 3.75 s: the first bar line after the start is at sample 180000
    const int bar = (int) std::lround (4.0 * 60.0 / sub::mood (0).tempo * 48000.0);
    const int blocksToBar = bar / 512 + 1, blocksPerBar = (int) std::ceil (bar / 512.0);

    // a roll while playing lands on the next bar
    {
        Player ref, rolled, later;
        for (auto* x : { &ref, &rolled, &later }) { x->start(); x->blocks (200); }
        rolled.p->rollWithSeed (55);
        later.p->rollWithSeed (55);
        check (rolled.p->waiting() == Waiting::roll && rolled.p->currentLoop() == ref.p->currentLoop(),
               "a roll pressed while the loop plays waits for the next bar");
        for (auto* x : { &ref, &rolled, &later }) x->blocks (blocksToBar - 200 + 8);
        const int first = firstDifference (ref.out, rolled.out);
        check (first >= bar && first < bar + 480, "... and lands on it", "first changed sample " + String (first) + ", the bar " + String (bar));
        rolled.p->handlePendingActions();
        check (rolled.p->waiting() == Waiting::nothing && rolled.p->currentLoop() == at55->currentLoop() && soundsOf (*rolled.p) == soundsOf (*at55),
               "... then the project has the rolled loop and sounds, the same as rolling while stopped");
        rolled.blocks (100);
        later.blocks (100);
        later.p->handlePendingActions();
        check (firstDifference (rolled.out, later.out) < 0, "... and that changes nothing in the sound");

        rolled.p->goBack();
        check (rolled.p->waiting() == Waiting::back && rolled.p->currentLoop() == at55->currentLoop(),
               "Back while playing also waits for the next bar");
        rolled.blocks (blocksPerBar);
        rolled.p->handlePendingActions();
        check (rolled.p->currentLoop() == ref.p->currentLoop() && soundsOf (*rolled.p) == soundsOf (*ref.p) && ! rolled.p->canGoBack(),
               "... then puts back the loop and sounds");
    }

    // Roll again replaces a waiting roll; Back cancels one
    {
        Player ref, twice, cancelled;
        for (auto* x : { &ref, &twice, &cancelled }) { x->start(); x->blocks (200); }
        twice.p->rollWithSeed (55);
        cancelled.p->rollWithSeed (55);
        for (auto* x : { &ref, &twice, &cancelled }) x->blocks (20);
        twice.p->rollWithSeed (66);
        cancelled.p->goBack();
        check (cancelled.p->waiting() == Waiting::nothing && ! cancelled.p->canGoBack(), "Back while a roll waits cancels it");
        for (auto* x : { &ref, &twice, &cancelled }) { x->blocks (blocksToBar - 220 + 8); x->p->handlePendingActions(); }
        check (firstDifference (ref.out, cancelled.out) < 0 && cancelled.p->currentLoop() == ref.p->currentLoop(), "... and it never plays");
        check (twice.p->currentLoop() == at66->currentLoop() && soundsOf (*twice.p) == soundsOf (*at66),
               "Roll again while one waits replaces it");
        twice.p->goBack();
        twice.blocks (blocksPerBar);
        twice.p->handlePendingActions();
        check (twice.p->currentLoop() == ref.p->currentLoop() && ! twice.p->canGoBack(), "... so one Back undoes it");
    }

    // a locked layer's knob moved while a roll waits stays where it was put
    {
        Player s;
        s.p->setLocked (sub::melodyLayer, true);
        s.start();
        s.blocks (200);
        s.p->rollWithSeed (55);
        setPlainOf (*s.p, ids::layerParam (sub::melodyLayer, "tone"), 0.9f);
        s.blocks (blocksToBar - 200 + 8);
        s.p->handlePendingActions();
        const float tone = plainOf (*s.p, ids::layerParam (sub::melodyLayer, "tone"));
        check (s.p->waiting() == Waiting::nothing && std::abs (tone - 0.9f) < 1.0e-6f,
               "a locked layer's knob moved while a roll waits stays where it was put", String (tone, 3));
    }

    // stopped: at once; and a waiting roll does not wait for audio that stopped coming
    {
        Player s;
        s.start (false);
        s.blocks (4);
        s.p->rollWithSeed (55);
        check (s.p->waiting() == Waiting::nothing && s.p->currentLoop() == at55->currentLoop(), "stopped, a roll lands at once");

        Player cut;
        cut.start();
        cut.blocks (4);
        cut.p->rollWithSeed (55);
        for (int i = 0; i < 12; ++i) cut.p->handlePendingActions();
        check (cut.p->waiting() == Waiting::nothing && cut.p->currentLoop() == at55->currentLoop(),
               "a roll waiting when the audio stops still lands");
    }

    // the DAW pressing the buttons
    {
        Player s;
        s.start (false);
        s.blocks (1);
        auto* roll = s.p->apvts.getParameter (ids::roll);
        const auto loop0 = s.p->currentLoop();
        roll->setValueNotifyingHost (1.0f);
        s.p->handlePendingActions();
        const auto loop1 = s.p->currentLoop();
        roll->setValueNotifyingHost (1.0f);
        s.p->handlePendingActions();
        const bool held = s.p->currentLoop() == loop1;
        roll->setValueNotifyingHost (0.0f);
        s.p->handlePendingActions();
        check (! (loop1 == loop0) && held && s.p->currentLoop() == loop1, "the DAW pressing Roll rolls; holding it or letting go does nothing");

        auto* back = s.p->apvts.getParameter (ids::back);
        back->setValueNotifyingHost (1.0f);
        back->setValueNotifyingHost (0.0f);
        s.p->handlePendingActions();
        check (s.p->currentLoop() == loop0, "the DAW pressing Back goes back");

        auto* play = s.p->apvts.getParameter (ids::play);
        play->setValueNotifyingHost (1.0f);
        play->setValueNotifyingHost (0.0f);
        s.blocks (1);
        const bool started = s.p->isOwnTransportPlaying();
        play->setValueNotifyingHost (1.0f);
        play->setValueNotifyingHost (0.0f);
        s.blocks (1);
        check (started && ! s.p->isOwnTransportPlaying(), "the DAW pressing Play / stop starts and stops the app's own loop");
    }

    // MIDI learn
    const String droneLock = ids::layerParam (sub::droneLayer, "lock");
    {
        Player s;
        s.start (false);
        s.blocks (1);
        s.p->startLearning (ids::volume);
        s.press (1, 60);
        const bool noteRefused = s.p->learningTarget() == ids::volume;
        s.cc (1, 21, 100);
        check (noteRefused && s.p->learningTarget().isEmpty() && s.p->midiAssignment (ids::volume) == "CC 21, channel 1",
               "MIDI learn: move a controller knob and it is Volume's (a pad cannot be a knob)", s.p->midiAssignment (ids::volume));
        s.cc (1, 21, 0);
        const float low = s.value (ids::volume);
        s.cc (1, 21, 127);
        const float high = s.value (ids::volume);
        s.cc (2, 21, 0);
        check (low == 0.0f && high == 1.0f && s.value (ids::volume) == 1.0f,
               "... Volume follows it through its whole range, on the channel it was learned on",
               String (low) + " .. " + String (high));

        s.p->startLearning (ids::roll);
        s.press (10, 36);
        check (s.p->midiAssignment (ids::roll) == "note C1, channel 10", "MIDI learn: press a pad and it is Roll's", s.p->midiAssignment (ids::roll));
        // before anything else saves the map (Forget does): learning saved it
        check (std::make_unique<SublyteProcessor>()->midiAssignment (ids::roll) == "note C1, channel 10",
               "... saved at once: a new Sublyte has it");

        s.p->startLearning (droneLock);
        s.cc (1, 30, 127);
        const bool learnedOnly = ! s.p->isLocked (sub::droneLayer);
        s.cc (1, 30, 0);
        s.cc (1, 30, 127);
        const bool on = s.p->isLocked (sub::droneLayer);
        s.cc (1, 30, 127);
        s.cc (1, 30, 0);
        const bool stays = s.p->isLocked (sub::droneLayer);
        s.cc (1, 30, 127);
        check (learnedOnly && on && stays && ! s.p->isLocked (sub::droneLayer), "a controller button flips a lock on each press, not on letting go");

        s.p->startLearning ("mood:5");
        s.press (10, 40);
        s.press (10, 40);
        check (s.p->currentLoop().mood == 5 && plainOf (*s.p, ids::tempo) == (float) sub::mood (5).tempo,
               "a pad on a mood clicks it: its scale, tempo and space");

        s.p->startLearning (ids::space);
        s.cc (1, 21, 64);
        check (s.p->midiAssignment (ids::space) == "CC 21, channel 1" && s.p->midiAssignment (ids::volume).isEmpty(),
               "learning a controller knob already in use moves it");
        s.p->forgetMidi (ids::space);
        const float space = s.value (ids::space);
        s.cc (1, 21, 0);
        check (s.p->midiAssignment (ids::space).isEmpty() && s.value (ids::space) == space, "Forget lets it go");
    }

    // kept on this computer: a new Sublyte has them, an open one picks up changes
    {
        Player pad;
        pad.start (false);
        pad.blocks (1);
        check (pad.p->midiAssignment (ids::roll) == "note C1, channel 10" && pad.p->midiAssignment (droneLock) == "CC 30, channel 1",
               "the assignments are kept: a new Sublyte has them");
        const auto loop0 = pad.p->currentLoop();
        pad.out.clear();
        pad.send (MidiMessage::noteOn (10, 36, (uint8) 100));
        pad.blocks (40);
        pad.send (MidiMessage::noteOff (10, 36));
        check (! (pad.p->currentLoop() == loop0) && peakOf (pad.out) == 0.0f, "the Roll pad rolls, and its note does not play",
               "peak " + String (peakOf (pad.out)));
        pad.out.clear();
        pad.send (MidiMessage::noteOn (10, 38, (uint8) 100));
        pad.blocks (40);
        pad.send (MidiMessage::noteOff (10, 38));
        check (peakOf (pad.out) > 0.0f, "... while other notes still play");

        Thread::sleep (20);   // a newer file time than the one pad read
        Player other;
        other.start (false);
        other.p->startLearning (ids::back);
        other.press (10, 37);
        for (int i = 0; i < 31; ++i) pad.p->handlePendingActions();
        check (pad.p->midiAssignment (ids::back) == "note C#1, channel 10", "an open Sublyte picks up an assignment made in another",
               pad.p->midiAssignment (ids::back));
    }

    // projects: 0.1.0's locks, and a button saved mid-press
    {
        auto a = std::make_unique<SublyteProcessor>();
        MemoryBlock state;
        a->getStateInformation (state);
        auto xml = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        // what 0.1.0 saved: no lock parameters; the locks in LOOP
        StringArray lockIds { ids::loopLock };
        for (int l = 0; l < sub::numLayers; ++l) lockIds.add (ids::layerParam (l, "lock"));
        auto* params = xml->getChildByName ("PARAMS");
        for (int i = params->getNumChildElements(); --i >= 0;)
            if (lockIds.contains (params->getChildElement (i)->getStringAttribute ("id")))
                params->removeChildElement (params->getChildElement (i), true);
        xml->getChildByName ("LOOP")->setAttribute ("locks", "10010");
        MemoryBlock old;
        AudioProcessor::copyXmlToBinary (*xml, old);
        auto b = std::make_unique<SublyteProcessor>();
        b->setStateInformation (old.getData(), (int) old.getSize());
        check (locksOf (*b) == "10010", "a project saved by 0.1.0 re-opens with its locks", locksOf (*b));
        xml->getChildByName ("LOOP")->setAttribute ("locks", "1");
        AudioProcessor::copyXmlToBinary (*xml, old);
        b->setStateInformation (old.getData(), (int) old.getSize());
        check (locksOf (*b) == "10000", "... and a damaged one opens with what it has", locksOf (*b));

        setPlainOf (*a, ids::roll, 1.0f);
        a->getStateInformation (state);
        auto c = std::make_unique<SublyteProcessor>();
        c->setStateInformation (state.getData(), (int) state.getSize());
        c->handlePendingActions();
        check (c->currentLoop() == a->currentLoop(), "a project saved mid-press does not roll on opening");
    }
}

// The right-click that starts MIDI learn (Learnable.h, the editor's menu).
MouseEvent mouseAt (Component& c, Point<float> at, ModifierKeys::Flags button)
{
    const auto now = Time::getCurrentTime();
    return MouseEvent (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (button), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                       &c, &c, now, at, now, 1, false);
}

// A mouse button pressed through the window's peer, the way the OS sends it, so
// JUCE delivers it to the control under the pointer and then to every mouse
// listener (the editor hears a control's right-click only as a listener).
// Returns a function that lets the button go again.
std::function<void()> pressThroughPeer (Component& top, Point<float> at, ModifierKeys::Flags button)
{
    auto* peer = top.getPeer();
    if (peer == nullptr) return [] {};
    const auto t = Time::currentTimeMillis();
    const auto mouse = MouseInputSource::InputSourceType::mouse;
    peer->handleMouseEvent (mouse, at, ModifierKeys (button), 0.0f, 0.0f, t);
    return [peer, at, t, mouse] { peer->handleMouseEvent (mouse, at, ModifierKeys(), 0.0f, 0.0f, t + 50); };
}

void testLearnUi()
{
    section ("MIDI learn on screen");

    Learnable<TextButton> button ("Roll", {});
    button.setBounds (0, 0, 100, 30);
    button.setVisible (true);
    button.getProperties().set ("learn", ids::roll);
    int clicks = 0;
    button.onClick = [&clicks] { ++clicks; };
    auto click = [&] (ModifierKeys::Flags which)
    {
        const auto e = mouseAt (button, { 50.0f, 15.0f }, which);
        button.mouseDown (e);
        button.mouseUp (e);
    };
    click (ModifierKeys::rightButtonModifier);
    const int afterRight = clicks;
    click (ModifierKeys::leftButtonModifier);
    check (afterRight == 0 && clicks == 1, "a right-click on a button does not press it", String (afterRight) + " / " + String (clicks));

    Learnable<Slider> slider;
    slider.setSliderStyle (Slider::LinearHorizontal);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRange (0.0, 1.0);
    slider.setValue (0.5);
    slider.setBounds (0, 0, 200, 30);
    slider.setVisible (true);
    slider.getProperties().set ("learn", ids::volume);
    auto press = [&] (ModifierKeys::Flags which)
    {
        const auto e = mouseAt (slider, { 190.0f, 15.0f }, which);
        slider.mouseDown (e);
        slider.mouseUp (e);
    };
    press (ModifierKeys::rightButtonModifier);
    const double afterRightValue = slider.getValue();
    press (ModifierKeys::leftButtonModifier);
    check (afterRightValue == 0.5 && slider.getValue() > 0.8, "... nor move a slider",
           String (afterRightValue, 2) + " / " + String (slider.getValue(), 2));

    auto p = std::make_unique<SublyteProcessor>();
    std::unique_ptr<AudioProcessorEditor> editor (p->createEditor());
    auto* ed = dynamic_cast<SublyteEditor*> (editor.get());
    editor->setSize (1000, 640);
    std::function<Component* (Component&, const String&)> find = [&find] (Component& c, const String& target) -> Component*
    {
        for (auto* child : c.getChildren())
        {
            if (child->getProperties()["learn"].toString() == target) return child;
            if (auto* found = find (*child, target)) return found;
        }
        return nullptr;
    };
    // every control the processor can learn has a place to right-click, except the fine-tune page's other layers
    StringArray missing;
    for (auto* prm : p->getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm); r != nullptr && find (*editor, r->paramID) == nullptr)
            missing.add (r->paramID);
    for (int m = 0; m < sub::numMoods; ++m)
        if (find (*editor, "mood:" + String (m)) == nullptr) missing.add ("mood:" + String (m));
    // the fine-tune page shows one layer at a time (the chords' until it is opened
    // for another), and the mood is learned one button at a time
    missing.strings.removeIf ([] (const String& id)
    {
        return id == ids::mood
            || (! id.startsWith ("chords_") && (id.endsWith ("_attack") || id.endsWith ("_release") || id.endsWith ("_width")
                                                || id.endsWith ("_move") || id.endsWith ("_air") || id.endsWith ("_shape")
                                                || id.endsWith ("_space") || id.endsWith ("_octave")));
    });
    check (missing.isEmpty(), "every DAW parameter and mood button can be right-clicked to learn",
           missing.isEmpty() ? String ("all") : "not: " + missing.joinIntoString (" "));

    if (auto* knob = find (*editor, ids::volume))
    {
        editor->setTopLeftPosition (-3000, -3000);   // a real window, off screen
        editor->addToDesktop (0);
        editor->setVisible (true);
        auto release = pressThroughPeer (*editor, editor->getLocalPoint (knob, knob->getLocalBounds().getCentre().toFloat()),
                                         ModifierKeys::rightButtonModifier);
        check (PopupMenu::dismissAllActiveMenus(), "right-clicking a control opens its MIDI menu");
        release();
        editor->removeFromDesktop();
        editor->setVisible (false);
    }
    ed->learnMidi (ids::spaceSize);
    check (p->learningTarget() == ids::spaceSize, "Learn MIDI in the menu starts learning that control");
}

// ---------------------------------------------------------------------------
// rules.md "Phones and tablets"

MouseEvent dragAt (Component& c, Point<float> from, Point<float> to)
{
    const auto now = Time::getCurrentTime();
    return MouseEvent (Desktop::getInstance().getMainMouseSource(), to, ModifierKeys (ModifierKeys::leftButtonModifier),
                       0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, 1, from.getDistanceFrom (to) > 4.0f);
}

// A finger swipe sent the way a phone sends one: through the window's peer, so
// JUCE delivers it to what is under the finger and then to every mouse
// listener. Calling a component's mouseUp directly skips that, and missed a
// swipe that turned two pages: a swipe starting between controls reached the
// editor twice, once as the component and once as its own listener.
void swipeThroughPeer (Component& top, Point<float> from, Point<float> to)
{
    auto* peer = top.getPeer();
    if (peer == nullptr) return;
    auto t = Time::currentTimeMillis();
    const ModifierKeys down (ModifierKeys::leftButtonModifier);
    const auto touchSource = MouseInputSource::InputSourceType::touch;
    peer->handleMouseEvent (touchSource, from, down, 1.0f, 0.0f, t);
    for (int i = 1; i <= 8; ++i)
        peer->handleMouseEvent (touchSource, from + (to - from) * ((float) i / 8.0f), down, 1.0f, 0.0f, t += 16);
    peer->handleMouseEvent (touchSource, to, ModifierKeys(), 0.0f, 0.0f, t += 16);
}

// Where a finger can land on the page: on the editor itself (between
// controls), or on a control that is not a knob or a slider (those turn
// instead). A swipe may then run past the window's edge: the touch stays with
// what it started on.
std::optional<Point<float>> pageSpot (Component& editor, Rectangle<int> area, bool onEditorItself)
{
    for (int y = area.getY() + 2; y < area.getBottom() - 2; y += 4)
        for (int x = area.getX() + 2; x < area.getRight() - 2; x += 4)
        {
            auto* hit = editor.getComponentAt (Point<int> (x, y));
            if (hit == nullptr || (hit == &editor) != onEditorItself) continue;
            bool turns = false;
            for (auto* c = hit; c != nullptr && c != &editor; c = c->getParentComponent())
                turns = turns || dynamic_cast<Slider*> (c) != nullptr;
            if (! turns) return Point<float> ((float) x, (float) y);
        }
    return std::nullopt;
}

// The controls a finger presses (outermost only: a slider's text box or a
// menu's text belongs to its slider or menu), with where they are on screen.
void fingerControls (Component& root, Component& c, std::vector<std::pair<Component*, Rectangle<int>>>& out)
{
    for (auto* child : c.getChildren())
    {
        if (! child->isVisible()) continue;
        auto* slider = dynamic_cast<Slider*> (child);
        if (slider != nullptr && slider->getSliderStyle() == Slider::IncDecButtons)
            fingerControls (root, *child, out);   // its - and + are what a finger presses
        else if (dynamic_cast<Button*> (child) || slider != nullptr || dynamic_cast<ComboBox*> (child))
            out.push_back ({ child, root.getLocalArea (child->getParentComponent(), child->getBounds()) });
        else
            fingerControls (root, *child, out);
    }
}

void testPhone()
{
    section ("Phones and tablets");

    auto p = std::make_unique<SublyteProcessor>();
    std::unique_ptr<AudioProcessorEditor> editor (p->createEditor());
    auto* ed = dynamic_cast<SublyteEditor*> (editor.get());

    // which layout where: the desktop window wherever it fits at 860 x 550 or bigger
    String wrong;
    for (auto [w, h, wantPhone] : { std::tuple { 1000, 640, false }, std::tuple { 860, 550, false }, std::tuple { 1600, 1024, false },
                                    std::tuple { 1180, 820, false }, std::tuple { 1024, 600, false }, std::tuple { 915, 412, true },
                                    std::tuple { 844, 390, true }, std::tuple { 640, 360, true }, std::tuple { 900, 540, true } })
    {
        editor->setSize (w, h);
        if (ed->phoneLayout() != wantPhone) wrong << w << "x" << h << " ";
    }
    check (wrong.isEmpty(), "the phone layout where the desktop window does not fit (phones), the desktop window where it does (tablets)",
           wrong.isEmpty() ? String ("9 sizes") : "wrong at " + wrong);

    // On every phone held sideways, from the smallest to the biggest: every control
    // on the shown page is on screen, finger-sized, clear of the others and of the
    // help line, and the other pages' controls are off screen
    const std::vector<std::tuple<int, int>> phones = { { 640, 360 }, { 667, 375 }, { 780, 360 }, { 844, 390 }, { 915, 412 }, { 932, 430 } };
    StringArray offScreen, tooSmall, overlapping, onTwoPages, underHelp;
    int controlsSeen = 0;
    for (int chords : { 4, 8 })
    {
        setPlainOf (*p, ids::chords, (float) chords);
        for (auto [w, h] : phones)
        {
            editor->setSize (w, h);
            std::map<Component*, int> pagesShowing;
            for (int pg = 0; pg < SublyteEditor::numPages; ++pg)
            {
                ed->showPage (pg, false);
                ed->refresh();
                std::vector<std::pair<Component*, Rectangle<int>>> controls;
                fingerControls (*editor, *editor, controls);
                const String where = String (w) + "x" + String (h) + " page " + String (pg) + ": ";
                std::vector<std::pair<Component*, Rectangle<int>>> shown;
                for (auto& [c, r] : controls)
                {
                    if (! r.intersects (editor->getLocalBounds())) continue;   // another page's
                    shown.push_back ({ c, r });
                    ++pagesShowing[c];
                    ++controlsSeen;
                    const String name = c->getName().isNotEmpty() ? c->getName()
                                      : (dynamic_cast<Button*> (c) ? dynamic_cast<Button*> (c)->getButtonText() : c->getComponentID());
                    if (! editor->getLocalBounds().contains (r)) offScreen.addIfNotAlreadyThere (where + name);
                    const auto* slider = dynamic_cast<Slider*> (c);
                    const bool linear = slider != nullptr && ! slider->isRotary();
                    if (std::min (r.getWidth(), r.getHeight()) < (linear ? 26 : 32))
                        tooSmall.addIfNotAlreadyThere (where + name + " " + String (r.getWidth()) + "x" + String (r.getHeight()));
                }
                for (size_t i = 0; i < shown.size(); ++i)
                    for (size_t j = i + 1; j < shown.size(); ++j)
                        if (shown[i].second.intersects (shown[j].second))
                            overlapping.addIfNotAlreadyThere (where + shown[i].second.toString() + " / " + shown[j].second.toString());
                const auto bottomOfPage = ed->phonePageArea().getBottom();
                for (auto& [c, r] : shown)
                    if (r.getBottom() > bottomOfPage) underHelp.addIfNotAlreadyThere (where + r.toString());
            }
            for (auto& [c, n] : pagesShowing)
                if (n != 1 && n != SublyteEditor::numPages) onTwoPages.add (String (w) + "x" + String (h) + ": " + String (n) + " pages");
        }
    }
    setPlainOf (*p, ids::chords, 4.0f);
    check (offScreen.isEmpty(), "phones: every control on the shown page is wholly on screen", offScreen.isEmpty() ? String (controlsSeen) + " seen" : offScreen.joinIntoString (", "));
    check (tooSmall.isEmpty(), "phones: buttons, menus and knobs at least 32 points, sliders 26", tooSmall.joinIntoString (", "));
    check (overlapping.isEmpty(), "phones: no two controls overlap", overlapping.joinIntoString (", "));
    check (underHelp.isEmpty(), "phones: the help line is clear of the controls", underHelp.joinIntoString (", "));
    check (onTwoPages.isEmpty(), "phones: a control is on one page, or on every page (the header)", onTwoPages.joinIntoString (", "));

    // Fine-tune and Instruments, which cover the page: finger-sized too, and on
    // screen (the instrument list scrolls: its switches only need the size)
    StringArray panelsWrong;
    int panelControls = 0;
    for (auto [w, h] : phones)
    {
        editor->setSize (w, h);
        ed->showPage (SublyteEditor::layersPage, false);
        for (int which = 0; which < 2; ++which)
        {
            if (which == 0) ed->openFineTune (sub::arpLayer);
            else ed->showInstruments (true, false);
            Component* panel = nullptr;
            for (auto* child : editor->getChildren())
                if ((which == 0 ? dynamic_cast<FineTunePanel*> (child) != nullptr : dynamic_cast<InstrumentPanel*> (child) != nullptr) && child->isVisible())
                    panel = child;
            if (panel == nullptr) { panelsWrong.add ("no panel " + String (which)); continue; }
            std::vector<std::pair<Component*, Rectangle<int>>> controls;
            fingerControls (*editor, *panel, controls);
            for (auto& [c, r] : controls)
            {
                ++panelControls;
                const bool scrolls = c->findParentComponentOfClass<Viewport>() != nullptr;
                const auto* slider = dynamic_cast<Slider*> (c);
                const bool linear = slider != nullptr && ! slider->isRotary();
                const String where = String (w) + "x" + String (h) + (which == 0 ? " fine-tune " : " instruments ")
                                   + (c->getName().isNotEmpty() ? c->getName() : (dynamic_cast<Button*> (c) ? dynamic_cast<Button*> (c)->getButtonText() : String())) + " ";
                if (std::min (r.getWidth(), r.getHeight()) < (linear ? 26 : 32)) panelsWrong.addIfNotAlreadyThere (where + String (r.getWidth()) + "x" + String (r.getHeight()));
                if (! scrolls && ! ed->phonePageArea().contains (r)) panelsWrong.addIfNotAlreadyThere (where + "off the page " + r.toString());
            }
            if (which == 0) ed->closeFineTune();
            else ed->showInstruments (false, false);
        }
    }
    check (panelsWrong.isEmpty(), "phones: Fine-tune and Instruments are finger-sized and on the page",
           panelsWrong.isEmpty() ? String (panelControls) + " seen" : panelsWrong.joinIntoString (", "));

    // pages: the names at the top, a sideways swipe, and not a swipe on a knob.
    // The swipes go through a window, as on the phone (swipeThroughPeer).
    touch::mouseCountsAsTouch() = true;
    editor->setSize (844, 390);
    editor->setTopLeftPosition (-3000, -3000);   // off the screen; the events do not need it seen
    editor->addToDesktop (0);
    editor->setVisible (true);
    {
        String steps;
        bool foundSpots = true;
        // swipe from between controls or from a control, by dx and dy, and note
        // the page it ends on (the slide is finished at once: no timer runs here)
        const auto swipe = [&] (bool fromEditor, float dx, float dy)
        {
            const auto from = pageSpot (*editor, ed->phonePageArea(), fromEditor);
            if (! from) { foundSpots = false; steps << (fromEditor ? "[no gap on " : "[no control on ") << ed->shownPage() << "]"; return; }
            swipeThroughPeer (*editor, *from, from->translated (dx, dy));
            ed->showPage (ed->shownPage(), false);
            steps << ed->shownPage();
        };
        ed->showPage (SublyteEditor::loopPage, false);
        swipe (true, -200.0f, 10.0f);    // Loop -> Layers, from between controls
        swipe (false, -200.0f, 0.0f);    // Layers -> Mix, from a control
        swipe (true, -200.0f, 0.0f);     // already the last page
        swipe (true, 200.0f, 0.0f);      // Mix -> Layers
        swipe (false, 200.0f, 10.0f);    // Layers -> Loop
        swipe (true, -30.0f, 0.0f);      // too short
        swipe (true, -120.0f, 100.0f);   // more down than across
        swipe (false, -30.0f, 0.0f);
        StringArray under;   // what a finger lands on across the page, if no place was found
        if (! foundSpots)
            for (int y = ed->phonePageArea().getY(); y < ed->phonePageArea().getBottom(); y += 40)
                for (int x = ed->phonePageArea().getX(); x < ed->phonePageArea().getRight(); x += 80)
                    if (auto* hit = editor->getComponentAt (Point<int> (x, y)))
                        under.addIfNotAlreadyThere (String (typeid (*hit).name()) + " " + hit->getName());
        check (foundSpots && steps == "12210000",
               "a sideways swipe turns one page, from a control or between controls; a short or a downward one does not",
               foundSpots ? steps : steps + ": no place to start a swipe in " + ed->phonePageArea().toString() + " on "
                                    + under.joinIntoString (", "));
    }

    std::function<Component* (Component&, const String&)> find = [&find] (Component& c, const String& target) -> Component*
    {
        for (auto* child : c.getChildren())
        {
            if (child->getProperties()["learn"].toString() == target) return child;
            if (auto* found = find (*child, target)) return found;
        }
        return nullptr;
    };
    ed->showPage (SublyteEditor::mixPage, false);
    if (auto* knob = dynamic_cast<Slider*> (find (*editor, ids::volume)))
    {
        knob->setValue (0.5 * (knob->getMinimum() + knob->getMaximum()));   // room to turn either way
        const double before = knob->getValue();
        const auto c = editor->getLocalPoint (knob, knob->getLocalBounds().getCentre()).toFloat();
        swipeThroughPeer (*editor, c, c.translated (120.0f, 0.0f));   // toward the Layers page
        const double after = knob->getValue();
        knob->setValue (before);
        check (ed->shownPage() == SublyteEditor::mixPage && after != before, "a swipe that starts on a knob turns the knob, not the page",
               String (ed->shownPage()) + ", " + String (before, 2) + " -> " + String (after, 2));
    }
    editor->removeFromDesktop();
    editor->setVisible (false);

    ed->openFineTune (sub::arpLayer);
    ed->showPage (SublyteEditor::loopPage);
    check (! ed->fineTuneShown(), "the page names close Fine-tune");
    ed->showInstruments (true, false);
    ed->showPage (SublyteEditor::layersPage);
    check (! ed->instrumentsShown(), "... and Instruments");

    // a touch: a tap presses, a swipe across a button does not, a long press opens the MIDI menu
    ed->showPage (SublyteEditor::loopPage, false);
    auto* roll = dynamic_cast<Learnable<DiceButton>*> (find (*editor, ids::roll));
    if (roll != nullptr)
    {
        // (a test's mouse is never over a button, so JUCE takes a drag off it: watch the press itself)
        struct Downs : Button::Listener
        {
            int n = 0;
            void buttonClicked (Button*) override {}
            void buttonStateChanged (Button* b) override { n += b->isDown() ? 1 : 0; }
        } downs;
        roll->addListener (&downs);
        const auto c = roll->getLocalBounds().getCentre().toFloat();
        roll->mouseDown (mouseAt (*roll, c, ModifierKeys::leftButtonModifier));
        roll->mouseDrag (dragAt (*roll, c, c.translated (-8.0f, 0.0f)));
        roll->mouseDrag (dragAt (*roll, c, c.translated (-60.0f, 0.0f)));
        roll->mouseUp (dragAt (*roll, c, c.translated (-60.0f, 0.0f)));
        const bool rolledBySwipe = p->canGoBack() || downs.n > 0;
        roll->removeListener (&downs);
        roll->mouseDown (mouseAt (*roll, c, ModifierKeys::leftButtonModifier));
        roll->longPressForTests();
        roll->mouseUp (mouseAt (*roll, c, ModifierKeys::leftButtonModifier));
        const bool rolledByLongPress = p->canGoBack();
        const auto menuFor = ed->lastLearnMenuForTests();
        PopupMenu::dismissAllActiveMenus();
        roll->mouseDown (mouseAt (*roll, c, ModifierKeys::leftButtonModifier));
        roll->mouseUp (mouseAt (*roll, c, ModifierKeys::leftButtonModifier));
        check (! rolledBySwipe, "a swipe across Roll does not press it or roll");
        check (! rolledByLongPress && menuFor == ids::roll, "a long press on Roll opens its MIDI menu, and does not roll", menuFor);
        check (p->canGoBack(), "a tap on Roll rolls");
    }
    else check (false, "Roll found");

    ed->showPage (SublyteEditor::mixPage, false);
    if (auto* knob = dynamic_cast<Learnable<Slider>*> (find (*editor, ids::volume)))
    {
        const double before = knob->getValue();
        const auto c = knob->getLocalBounds().getCentre().toFloat();
        knob->mouseDown (mouseAt (*knob, c, ModifierKeys::leftButtonModifier));
        knob->longPressForTests();
        knob->mouseDrag (dragAt (*knob, c, c.translated (0.0f, -80.0f)));
        knob->mouseUp (dragAt (*knob, c, c.translated (0.0f, -80.0f)));
        const auto menuFor = ed->lastLearnMenuForTests();
        PopupMenu::dismissAllActiveMenus();
        check (menuFor == ids::volume && knob->getValue() == before, "a long press on a knob opens its MIDI menu and leaves the knob alone", menuFor);
        knob->mouseDown (mouseAt (*knob, c, ModifierKeys::leftButtonModifier));
        knob->mouseDrag (dragAt (*knob, c, c.translated (0.0f, -80.0f)));
        knob->mouseUp (dragAt (*knob, c, c.translated (0.0f, -80.0f)));
        check (knob->getValue() > before, "a drag on a knob turns it", String (before, 2) + " -> " + String (knob->getValue(), 2));
    }
    else check (false, "the Volume knob found");

    ed->showPage (SublyteEditor::layersPage, false);
    const auto soundId = ids::layerParam (sub::droneLayer, "sound");
    if (auto* menu = dynamic_cast<Learnable<ComboBox>*> (find (*editor, soundId)))
    {
        const auto c = menu->getLocalBounds().getCentre().toFloat();
        menu->mouseDown (mouseAt (*menu, c, ModifierKeys::leftButtonModifier));
        menu->longPressForTests();
        menu->mouseUp (mouseAt (*menu, c, ModifierKeys::leftButtonModifier));
        check (ed->lastLearnMenuForTests() == soundId, "a long press on a sound menu opens its MIDI menu", ed->lastLearnMenuForTests());
        PopupMenu::dismissAllActiveMenus();
    }
    else check (false, "the Drone's sound menu found");

    // the help line: a touched control's help stays a few seconds, then the notes of the scale
    ed->showPage (SublyteEditor::loopPage, false);
    for (int i = 0; i < 30 * 10; ++i) ed->refresh();   // the first help has gone
    const bool restsOnNotes = ed->helpText().startsWith ("Notes in ");
    if (roll != nullptr)
    {
        ed->pointerEntered (mouseAt (*roll, {}, ModifierKeys::leftButtonModifier));
        ed->pointerExited (mouseAt (*roll, {}, ModifierKeys::leftButtonModifier));
        for (int i = 0; i < 30 * 3; ++i) ed->refresh();
        const bool stays = ed->helpText().startsWith ("Roll new chords");
        for (int i = 0; i < 30 * 2; ++i) ed->refresh();
        check (restsOnNotes && stays && ed->helpText().startsWith ("Notes in "),
               "phones: the help line shows the notes of the scale, and a touched control's help for a few seconds", ed->helpText());
    }
    ed->learnMidi (ids::volume);
    ed->refresh();
    check (ed->helpText().contains ("Press and hold it again to stop"), "on a touch screen the help says press and hold, not right-click", ed->helpText());
    p->stopLearning();
    touch::mouseCountsAsTouch() = false;

    // a tablet: the desktop window, fitted and centred
    editor->setSize (1180, 820);
    std::vector<std::pair<Component*, Rectangle<int>>> controls;
    fingerControls (*editor, *editor, controls);
    int outside = 0;
    for (auto& [c, r] : controls) outside += editor->getLocalBounds().contains (r) ? 0 : 1;
    check (! ed->phoneLayout() && outside == 0, "a tablet gets the desktop window, every control on screen", String (outside) + " outside");
    editor.reset();
}

// ---------------------------------------------------------------------------
// rules.md "More strings and an instrument panel"
void testInstruments()
{
    section ("Instruments on and off");
    using Waiting = SublyteProcessor::Waiting;
    const auto file = InstrumentChoices::defaultFile();
    auto allOn = [&file] { file.deleteFile(); };   // no list: everything on
    allOn();
    check (file.isAChildOf (settingsDir), "the instrument list is kept in the tests' own folder", file.getFullPathName());

    auto soundOf = [] (SublyteProcessor& p, int l) { return (int) plainOf (p, ids::layerParam (l, "sound")); };
    auto playingOn = [&soundOf] (SublyteProcessor& p, int l) { return sub::instrumentOf (l, soundOf (p, l)); };
    auto everyLayerOn = [&playingOn] (SublyteProcessor& p)
    {
        String bad;
        for (int l = 0; l < sub::numLayers; ++l)
            if (const int i = playingOn (p, l); i >= 0 && ! p.isInstrumentOn (i)) bad << sub::layerName (l) << ":" << sub::instrumentName (i) << " ";
        return bad;
    };

    // the panel's list: every finished sound is in it once, and offered somewhere
    {
        String unlisted, unoffered, twice;
        for (int l = 0; l < sub::numLayers; ++l)
            for (int p = 0; p < sub::numPresets (l); ++p)
                if (sub::diceCanPick (l, p) && sub::instrumentOf (l, p) < 0) unlisted << sub::preset (l, p).name << " ";
        for (int i = 0; i < sub::numInstruments(); ++i)
        {
            bool offered = false;
            for (int l = 0; l < sub::numLayers; ++l) offered = offered || sub::presetOf (l, i) >= 0;
            if (! offered) unoffered << sub::instrumentName (i) << " ";
            for (int j = 0; j < i; ++j)
                if (String (sub::instrumentName (i)) == sub::instrumentName (j)) twice << sub::instrumentName (i) << " ";
        }
        check (unlisted.isEmpty() && twice.isEmpty(), "every finished sound is in the instrument panel, once", unlisted + twice);
        check (unoffered.isEmpty(), "every instrument in the panel is on some layer's list", unoffered);
        check (sub::numInstruments() <= 64, "the instruments fit the on / off list", String (sub::numInstruments()));
        check (instrumentNamed ("Blank Synth") < 0, "Blank Synth is not in the panel");
    }

    // the dice skip what is off
    {
        int offPicked = 0, stuck = 0;
        for (int l = 0; l < sub::numLayers; ++l)
            for (uint32_t seed = 1; seed <= 300; ++seed)
            {
                const auto on = (sub::InstrumentMask) ((uint64_t) seed * 0x9E3779B97F4A7C15ull);   // about half off
                const int current = 0, got = sub::rollSound (l, current, seed, on);
                bool any = false;
                for (int p = 1; p < sub::numPresets (l); ++p)
                    any = any || (sub::diceCanPick (l, p) && sub::isOn (on, sub::instrumentOf (l, p)));
                if (got != current && ! sub::isOn (on, sub::instrumentOf (l, got))) ++offPicked;
                if (any && got == current) ++stuck;
            }
        check (offPicked == 0, "the dice never pick an instrument that is off", String (offPicked));
        check (stuck == 0, "... and still pick one that is on", String (stuck));
    }

    // off: the layer playing it changes at once, a locked one too, as made; not a step for Back
    {
        allOn();
        auto p = std::make_unique<SublyteProcessor>();
        const int l = sub::chordsLayer, was = playingOn (*p, l);
        p->setLocked (l, true);
        setPlainOf (*p, ids::layerParam (l, "tone"), 0.8f);
        setPlainOf (*p, ids::layerParam (l, "octave"), 1.0f);
        String othersBefore;
        for (int o = 0; o < sub::numLayers; ++o)
            if (playingOn (*p, o) != was) othersBefore << o << ":" << soundOf (*p, o) << " ";
        const int refused = p->setInstrumentOn (was, false);
        const int now = playingOn (*p, l);
        check (refused < 0 && ! p->isInstrumentOn (was) && now >= 0 && now != was && p->isInstrumentOn (now),
               "turning off what a layer plays changes it at once to one that is on",
               String (sub::instrumentName (was)) + " -> " + sub::instrumentName (now));
        check (p->isLocked (l), "... a locked layer too, and it stays locked");
        check (plainOf (*p, ids::layerParam (l, "tone")) == 0.5f && plainOf (*p, ids::layerParam (l, "octave")) == 0.0f,
               "... and the new one arrives as made");
        check (! p->canGoBack(), "... and it is not a step Back undoes");
        String othersAfter;
        for (int o = 0; o < sub::numLayers; ++o)
            if (othersBefore.contains (String (o) + ":")) othersAfter << o << ":" << soundOf (*p, o) << " ";
        check (othersAfter == othersBefore, "... and layers playing something else keep it", othersBefore + "/ " + othersAfter);

        check (file.existsAsFile(), "the list is saved at once");
        auto q = std::make_unique<SublyteProcessor>();
        check (! q->isInstrumentOn (was), "a new Sublyte has it off too");
        check (soundOf (*q, l) != 0 && everyLayerOn (*q).isEmpty(),
               "a new Sublyte starting on an instrument that is off here changes it", everyLayerOn (*q));
        p->setInstrumentOn (was, true);
        check (p->isInstrumentOn (was) && ! file.loadFileAsString().contains (sub::instrumentName (was)), "... and on again");
    }

    // a layer's last instrument stays on
    {
        allOn();
        auto p = std::make_unique<SublyteProcessor>();
        const int l = sub::droneLayer;
        std::vector<int> offered;
        for (int i = 0; i < sub::numInstruments(); ++i)
            if (sub::presetOf (l, i) >= 0) offered.push_back (i);
        int refused = -1, at = -1;
        for (size_t n = 0; n < offered.size() && refused < 0; ++n)
            if ((refused = p->setInstrumentOn (offered[n], false)) >= 0) at = (int) n;
        check (refused == l && at == (int) offered.size() - 1 && p->isInstrumentOn (offered.back()),
               "a layer's last instrument cannot be turned off", String (at + 1) + " of " + String ((int) offered.size()));
        check (playingOn (*p, l) == offered.back(), "... and that layer plays it");
        p->rollWithSeed (3);
        check (everyLayerOn (*p).isEmpty(), "... and a roll keeps every layer on instruments that are on", everyLayerOn (*p));
    }

    // a saved project opens as it was saved; a DAW can still choose any instrument
    {
        allOn();
        auto a = std::make_unique<SublyteProcessor>();
        a->rollWithSeed (21);
        MemoryBlock state;
        a->getStateInformation (state);
        const auto saved = soundsOf (*a);
        a->setInstrumentOn (playingOn (*a, sub::melodyLayer), false);
        auto b = std::make_unique<SublyteProcessor>();
        b->setStateInformation (state.getData(), (int) state.getSize());
        for (int i = 0; i < 40; ++i) b->handlePendingActions();
        check (soundsOf (*b) == saved, "a saved project opens as it was saved, with an instrument that is off here",
               saved + " / " + soundsOf (*b));
        const int harp = instrumentNamed ("Harp");
        a->setInstrumentOn (harp, false);
        for (int i = 0; i < 40; ++i) b->handlePendingActions();
        setPlainOf (*b, ids::layerParam (sub::arpLayer, "sound"), (float) sub::presetOf (sub::arpLayer, harp));
        for (int i = 0; i < 40; ++i) b->handlePendingActions();
        check (! b->isInstrumentOn (harp) && playingOn (*b, sub::arpLayer) == harp, "a DAW can still choose an instrument that is off");
    }

    // another open Sublyte: its menus and dice follow the list; what it plays does not change
    {
        allOn();
        auto a = std::make_unique<SublyteProcessor>(), b = std::make_unique<SublyteProcessor>();
        const int x = playingOn (*b, sub::chordsLayer);
        const auto sounds = soundsOf (*b);
        const int version = b->instrumentsVersion();
        a->setInstrumentOn (x, false);
        for (int i = 0; i < 31; ++i) b->handlePendingActions();
        check (! b->isInstrumentOn (x) && b->instrumentsVersion() != version, "another open Sublyte picks up the list");
        check (soundsOf (*b) == sounds, "... and what it plays does not change", sounds + " / " + soundsOf (*b));
        String landedOff;
        for (uint32_t s = 4; s < 40; ++s)
        {
            b->rollWithSeed (s);
            landedOff << everyLayerOn (*b);
        }
        check (landedOff.isEmpty(), "... and its dice skip what is off", landedOff);
    }

    // with two instruments on, every roll moves the layer to the other one
    {
        allOn();
        auto p = std::make_unique<SublyteProcessor>();
        const int l = sub::chordsLayer, a = playingOn (*p, l);
        int b = -1, refusals = 0;
        for (int i = 0; i < sub::numInstruments(); ++i)
            if (sub::presetOf (l, i) >= 0 && i != a)
            {
                if (b < 0) b = i;
                else refusals += p->setInstrumentOn (i, false) >= 0 ? 1 : 0;
            }
        int same = 0;
        String path;
        for (uint32_t s = 1; s <= 12; ++s)
        {
            const int before = soundOf (*p, l);
            p->rollWithSeed (s);
            same += soundOf (*p, l) == before ? 1 : 0;
            path << sub::instrumentName (playingOn (*p, l)) << ", ";
        }
        check (refusals == 0 && same == 0, "with two instruments on, every roll moves a layer to the other one", path);
    }

    // a roll waiting for its bar lands on an instrument that is on
    {
        allOn();
        Player pl;
        pl.start();
        pl.blocks (200);
        const uint32_t seed = 55;
        const int coming = sub::instrumentOf (sub::arpLayer, sub::rollSound (sub::arpLayer, soundOf (*pl.p, sub::arpLayer), seed));
        pl.p->rollWithSeed (seed);
        pl.p->setInstrumentOn (coming, false);
        check (pl.p->waiting() == Waiting::roll, "turning off an instrument while a roll waits: the roll still waits");
        pl.blocks (400);
        pl.p->handlePendingActions();
        const int landed = playingOn (*pl.p, sub::arpLayer);
        check (pl.p->waiting() == Waiting::nothing && landed != coming && pl.p->isInstrumentOn (landed),
               "... and lands on an instrument that is on", String (sub::instrumentName (coming)) + " -> " + sub::instrumentName (landed));
    }

    // Back to an instrument turned off since: it changes, as turning it off would
    {
        allOn();
        auto p = std::make_unique<SublyteProcessor>();
        const auto loop0 = p->currentLoop();
        const int was = playingOn (*p, sub::melodyLayer);
        p->rollWithSeed (8);
        p->setInstrumentOn (was, false);
        p->goBack();
        const int back = playingOn (*p, sub::melodyLayer);
        check (back != was && p->isInstrumentOn (back) && p->currentLoop() == loop0,
               "Back to an instrument that is off since: the rest goes back, that layer changes",
               String (sub::instrumentName (was)) + " -> " + sub::instrumentName (back));
    }

    // the panel and the menus
    {
        allOn();
        auto p = std::make_unique<SublyteProcessor>();
        std::unique_ptr<AudioProcessorEditor> editor (p->createEditor());
        auto* ed = dynamic_cast<SublyteEditor*> (editor.get());
        editor->setSize (1000, 640);
        auto& card = ed->layerCardForTests (sub::arpLayer);
        check ((int) card.soundMenuPresets().size() == sub::numPresets (sub::arpLayer), "with everything on, a layer's menu lists all its sounds");

        ed->showInstruments (true, false);
        auto& panel = ed->instrumentPanelForTests();
        check (panel.isVisible() && panel.getRight() <= editor->getWidth() && panel.getX() > editor->getWidth() / 3,
               "the Instruments button opens the panel over the right side", panel.getBounds().toString());
        int unlit = 0;
        for (int l = 0; l < sub::numLayers; ++l)
            if (auto* row = panel.rowFor (playingOn (*p, l)); row == nullptr || ! row->playing[l]) ++unlit;
        check (unlit == 0, "the panel lights the layers playing each instrument", String (unlit) + " not lit");

        const int harp = instrumentNamed ("Harp"), harpPreset = sub::presetOf (sub::arpLayer, harp);
        if (playingOn (*p, sub::arpLayer) == harp) setPlainOf (*p, ids::layerParam (sub::arpLayer, "sound"), (float) sub::presetOf (sub::arpLayer, instrumentNamed ("Piano")));
        panel.rowFor (harp)->toggle.setToggleState (false, sendNotificationSync);
        ed->refresh();
        auto items = card.soundMenuPresets();
        auto lists = [&items] (int preset) { return std::find (items.begin(), items.end(), preset) != items.end(); };
        check (! p->isInstrumentOn (harp) && ! lists (harpPreset), "its switch turns an instrument off, and the menus leave it out");
        check (lists (presetNamed (sub::arpLayer, "Blank Synth")), "... Blank Synth stays in the menus");
        setPlainOf (*p, ids::layerParam (sub::arpLayer, "sound"), (float) harpPreset);
        items = card.soundMenuPresets();
        check (lists (harpPreset) && card.sound.getSelectedId() == harpPreset + 1, "... and one a DAW chose shows while it plays");
        const int pianoPreset = sub::presetOf (sub::arpLayer, instrumentNamed ("Piano"));
        card.sound.setSelectedId (pianoPreset + 1, sendNotificationSync);
        check (soundOf (*p, sub::arpLayer) == pianoPreset, "picking from a menu still sets the sound", String (soundOf (*p, sub::arpLayer)));

        std::vector<int> drone;
        for (int i = 0; i < sub::numInstruments(); ++i)
            if (sub::presetOf (sub::droneLayer, i) >= 0) drone.push_back (i);
        for (int i : drone) panel.rowFor (i)->toggle.setToggleState (false, sendNotificationSync);
        check (panel.rowFor (drone.back())->toggle.getToggleState() && p->isInstrumentOn (drone.back())
                   && ed->helpText().contains ("stays on") && ed->helpText().contains (sub::layerName (sub::droneLayer)),
               "a layer's last switch stays on, and the help line says why", ed->helpText());

        ed->showInstruments (false, false);
        check (! panel.isVisible(), "Done closes it");
        editor.reset();
    }
    allOn();
}

// ---------------------------------------------------------------------------
// the built plugin, loaded like a DAW loads it
struct TestPlayHead : public AudioPlayHead
{
    double bpm = 90.0, sr = 48000.0;
    int64 samplePos = 0;
    bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setTimeInSamples (samplePos);
        info.setPpqPosition ((double) samplePos / sr * bpm / 60.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setIsPlaying (playing);
        return info;
    }
};

std::unique_ptr<AudioPluginInstance> loadPlugin (const String& path, double sr, int block)
{
    static AudioPluginFormatManager fm;
    if (fm.getNumFormats() == 0) addDefaultFormatsToManager (fm);
    OwnedArray<PluginDescription> types;
    for (auto* f : fm.getFormats()) f->findAllTypesForFile (types, path);
    if (types.isEmpty()) return {};
    String error;
    return fm.createPluginInstance (*types[0], sr, block, error);
}

std::vector<float> renderPlugin (AudioPluginInstance& p, TestPlayHead& ph, double seconds, int block = 512)
{
    const int total = (int) (seconds * ph.sr);
    std::vector<float> out ((size_t) total, 0.0f);
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i);
        if (ph.playing) ph.samplePos += n;
    }
    return out;
}

// rules.md "Home-screen widget and playing in the background": the buttons of
// the Android widget and notification (src/plugin/QuickControls.h, which the
// phone calls). Android itself is tested on CI's emulator.
void testWidget()
{
    section ("The home-screen widget's buttons");
    using quick::Action;
    using Waiting = SublyteProcessor::Waiting;
    const int calm = 0, dreamy = 2, dark = 4;
    auto near = [] (float a, double b) { return std::abs (a - (float) b) < 0.01f; };

    // Play on a mood's widget, then Stop on another one
    {
        auto p = std::make_unique<SublyteProcessor>();
        quick::press (*p, Action::play, dreamy);
        check (p->currentLoop().mood == dreamy && near (plainOf (*p, ids::tempo), sub::mood (dreamy).tempo) && p->isOwnTransportPlaying(),
               "Play on a widget switches to its mood (with its tempo, as the mood button does) and plays");
        check (quick::playingMood (*p) == dreamy, "... so that widget shows Stop, and no other one does");
        setPlainOf (*p, ids::key, 7.0f);
        check (quick::nowPlaying (*p) == String (CharPointer_UTF8 ("Dreamy \xc2\xb7 G lydian")),
               "the notification says the mood and the key", quick::nowPlaying (*p));
        quick::press (*p, Action::stop, calm);
        check (! p->isOwnTransportPlaying() && quick::playingMood (*p) == -1 && p->currentLoop().mood == dreamy,
               "Stop stops whatever plays, from any mood's widget, and changes nothing else");
    }

    // Roll while stopped
    {
        auto p = std::make_unique<SublyteProcessor>();
        const auto before = p->currentLoop();
        quick::press (*p, Action::roll, dark);
        check (p->currentLoop().mood == dark && p->currentLoop().seed != before.seed && p->canGoBack()
                   && p->waiting() == Waiting::nothing && ! p->isOwnTransportPlaying(),
               "Roll while stopped: the widget's mood, and a new loop at once, without a sound");
        setPlainOf (*p, ids::tempo, 90.0f);
        const auto rolled = p->currentLoop();
        quick::press (*p, Action::roll, dark);
        check (near (plainOf (*p, ids::tempo), 90.0) && p->currentLoop().seed != rolled.seed,
               "Roll on the widget of the mood Sublyte is in keeps your tempo, and rolls");
        quick::press (*p, Action::play, 99);
        check (p->isOwnTransportPlaying() && p->currentLoop().mood == dark,
               "a mood that does not exist: Play plays the mood Sublyte is in");
    }

    // Play on another mood's widget while the loop plays: as pressing that mood in the app
    {
        Player ref, pressed;
        for (auto* x : { &ref, &pressed }) { x->start(); x->blocks (300); }
        ref.p->applyMood (dark);
        quick::press (*pressed.p, Action::play, dark);
        for (auto* x : { &ref, &pressed }) x->blocks (300);
        check (pressed.p->isOwnTransportPlaying() && pressed.p->currentLoop().mood == dark && firstDifference (ref.out, pressed.out) < 0,
               "Play on another mood's widget while the loop plays: it plays on in that mood, without starting over",
               "first difference at sample " + String (firstDifference (ref.out, pressed.out)));
    }

    // The notification's Roll, while the loop plays
    {
        Player x;
        x.start();
        x.blocks (50);
        quick::press (*x.p, Action::roll, quick::currentMood);
        check (x.p->waiting() == Waiting::roll && x.p->currentLoop().mood == calm && quick::playingMood (*x.p) == calm,
               "the notification's Roll, while the loop plays: in the mood that plays, landing on the next bar");
    }
}

void testPlugin (const String& path)
{
    section ("The built plugin: " + File (path).getFileName());
    const double sr = 48000.0;
    auto a = loadPlugin (path, sr, 512);
    check (a != nullptr, "loads like a DAW loads it");
    if (a == nullptr) return;
    check (a->getName() == "Sublyte", "is called Sublyte", a->getName());
    check (a->acceptsMidi() && a->getPluginDescription().isInstrument, "is an instrument that takes MIDI");

    std::map<String, AudioProcessorParameter*> byName;
    for (auto* prm : a->getParameters()) byName[prm->getName (100)] = prm;
    bool namesOk = true;
    for (auto* n : { "Mood", "Key", "Chords", "Bars per chord", "Tempo", "Variation", "Space", "Volume",
                     "Chords volume", "Drone sound", "Arpeggio on", "Melody real/synth",
                     "Roll", "Back", "Play / stop", "Chords lock", "Drone sound lock" })
        namesOk = namesOk && byName.count (n) > 0;
    check (namesOk, "has its parameters", String ((int) a->getParameters().size()) + " parameters");

    TestPlayHead ph;
    ph.sr = sr;
    a->setPlayHead (&ph);
    a->setNonRealtime (true);

    ph.playing = false;
    a->prepareToPlay (sr, 512);
    auto quiet = renderPlugin (*a, ph, 2.0);
    check (peakOf (quiet) == 0.0f, "silent while the DAW is stopped");

    ph.playing = true;
    ph.samplePos = 0;
    a->prepareToPlay (sr, 512);
    auto played = renderPlugin (*a, ph, 10.0);
    check (rmsDb (played, sr, 0.0, 10.0) > -35.0, "plays when the DAW plays", String (rmsDb (played, sr, 0.0, 10.0), 1) + " dB");
    check (peakOf (played) <= 1.0f && allFinite (played), "clean output", String (peakOf (played), 3));

    ph.playing = false;
    auto after = renderPlugin (*a, ph, 22.0);
    check (rmsDb (after, sr, 20.0, 22.0) < -90.0, "fades to silence when the DAW stops", String (rmsDb (after, sr, 20.0, 22.0), 1) + " dB");

    // A saved project re-opens with the same loop and sound.
    if (auto* moodParam = byName["Mood"]) moodParam->setValueNotifyingHost (2.0f / (sub::numMoods - 1));
    MemoryBlock state;
    a->getStateInformation (state);
    auto b = loadPlugin (path, sr, 512);
    if (b != nullptr)
    {
        b->setStateInformation (state.getData(), (int) state.getSize());
        TestPlayHead pb;
        pb.sr = sr;
        b->setPlayHead (&pb);
        b->setNonRealtime (true);
        b->prepareToPlay (sr, 512);
        // JUCE's VST3 host skips prepareToPlay when nothing changed (as DAWs
        // do), so release first: a reopened project starts from a fresh prepare.
        ph.playing = true;
        ph.samplePos = 0;
        a->releaseResources();
        a->prepareToPlay (sr, 512);
        const auto x = renderPlugin (*a, ph, 6.0), y = renderPlugin (*b, pb, 6.0);
        float diff = 0.0f;
        for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, std::abs (x[i] - y[i]));
        MemoryBlock stateA, stateB;
        a->getStateInformation (stateA);
        b->getStateInformation (stateB);
        check (stateA == stateB, "a saved project re-opens with the same settings and loop");
        if (stateA != stateB)
        {
            auto xa = AudioProcessor::getXmlFromBinary (stateA.getData(), (int) stateA.getSize());
            auto xb = AudioProcessor::getXmlFromBinary (stateB.getData(), (int) stateB.getSize());
            if (xa != nullptr && xb != nullptr)
                std::cout << "        saved:    " << xa->toString (XmlElement::TextFormat().singleLine()).substring (0, 600) << "\n"
                          << "        reopened: " << xb->toString (XmlElement::TextFormat().singleLine()).substring (0, 600) << "\n";
        }
        check (diff < 1.0e-6f, "a saved project re-opens sounding the same", String (diff, 8));
        b->releaseResources();
        b->setPlayHead (nullptr);
    }
    a->releaseResources();
    a->setPlayHead (nullptr);
}

// ---------------------------------------------------------------------------
bool writeWav (const File& file, const std::vector<float>& L, const std::vector<float>& R, double sr)
{
    file.deleteFile();
    std::unique_ptr<OutputStream> stream = std::make_unique<FileOutputStream> (file);
    WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (16));
    if (writer == nullptr) return false;
    AudioBuffer<float> buf (2, (int) L.size());
    buf.copyFrom (0, 0, L.data(), (int) L.size());
    buf.copyFrom (1, 0, R.data(), (int) R.size());
    return writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
}

int demos (const File& dir)
{
    dir.createDirectory();
    // Through the whole processor, as the app plays: clicking the mood sets its
    // tempo and space; then a minute of the loop, stop, and the tail.
    // Sounds: chords, drone, arpeggio, melody (indexes into each layer's list).
    // Mood knobs: brightness, softness, motion, density (0.5 = as made).
    struct Demo { const char* file; int mood; uint32_t seed; int sounds[sub::numLayers]; float knobs[4]; };
    const Demo list[] = {
        { "demo-1-calm.wav",     0, 201, { 0, 0, 0, 0 }, { 0.5f, 0.5f, 0.5f, 0.5f } },
        { "demo-2-hopeful.wav",  1, 202, { 0, 0, 1, 0 }, { 0.6f, 0.5f, 0.5f, 0.6f } },
        { "demo-3-dreamy.wav",   2, 203, { 2, 1, 3, 1 }, { 0.5f, 0.6f, 0.6f, 0.5f } },
        { "demo-4-wistful.wav",  3, 204, { 1, 0, 1, 0 }, { 0.45f, 0.5f, 0.5f, 0.5f } },
        { "demo-5-dark.wav",     4, 205, { 1, 1, 2, 0 }, { 0.35f, 0.6f, 0.5f, 0.5f } },
        { "demo-6-floating.wav", 5, 206, { 2, 2, 3, 1 }, { 0.5f, 0.75f, 0.6f, 0.3f } },
        { "demo-7-nocturne.wav", 6, 207, { 3, 1, 1, 4 }, { 0.4f, 0.55f, 0.5f, 0.5f } },
        { "demo-8-ancient.wav",  7, 208, { 1, 0, 2, 2 }, { 0.5f, 0.5f, 0.5f, 0.45f } },
        { "demo-9-glow.wav",     8, 209, { 0, 1, 0, 1 }, { 0.6f, 0.6f, 0.5f, 0.8f } },
    };
    const juce::String* knobIds[4] = { &ids::brightness, &ids::softness, &ids::motion, &ids::density };
    const double sr = 48000.0;
    const int block = 512;
    for (auto& d : list)
    {
        auto p = std::make_unique<SublyteProcessor>();
        p->applyMood (d.mood);
        p->rollDiceWithSeed (d.seed);
        for (int k = 0; k < sub::numLayers; ++k) setPlainOf (*p, ids::layerParam (k, "sound"), (float) d.sounds[k]);
        for (int k = 0; k < 4; ++k) setPlainOf (*p, *knobIds[k], d.knobs[k]);
        p->prepareToPlay (sr, block);

        std::vector<float> L, R;
        AudioBuffer<float> buf (2, block);
        MidiBuffer midi;
        auto run = [&] (double seconds)
        {
            for (int i = 0; i < (int) (seconds * sr / block); ++i)
            {
                buf.clear();
                p->processBlock (buf, midi);
                L.insert (L.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
                R.insert (R.end(), buf.getReadPointer (1), buf.getReadPointer (1) + block);
            }
        };
        p->setPlaying (true);
        run (60.0);
        p->setPlaying (false);
        run (10.0);   // the release and the reverb's tail
        p->releaseResources();

        const auto path = dir.getChildFile (d.file);
        writeWav (path, L, R, sr);
        const auto loop = p->currentLoop();
        StringArray chords, sounds;
        for (int i = 0; i < loop.numChords; ++i) chords.add (sub::chordName (loop, loop.chords[(size_t) i]));
        for (int k = 0; k < sub::numLayers; ++k) sounds.add (sub::preset (k, d.sounds[k]).name);
        std::cout << "  wrote " << path.getFileName() << "  " << sub::moodName (d.mood) << ", " << sub::keyName (loop) << ", "
                  << plainOf (*p, ids::tempo) << " BPM: " << chords.joinIntoString (" ") << "  [" << sounds.joinIntoString (", ") << "]\n";
    }
    return 0;
}

int bench()
{
    auto rig = std::make_unique<Rig>();
    rig->params.arpRate = 2;
    rig->transport.playing = true;
    const auto t0 = Time::getMillisecondCounterHiRes();
    rig->render (60.0);
    const double ms = Time::getMillisecondCounterHiRes() - t0;
    std::cout << "60 s of audio, all four layers, rippling arpeggio: " << String (ms, 0) << " ms = "
              << String (60000.0 / ms, 1) << "x real time (" << String (ms / 600.0, 2) << "% of one core)\n";
    return 0;
}

int snapshots (const File& dir)
{
    dir.createDirectory();
    AudioProcessor::setTypeOfNextNewPlugin (AudioProcessor::wrapperType_Standalone);
    auto proc = std::make_unique<SublyteProcessor>();
    AudioProcessor::setTypeOfNextNewPlugin (AudioProcessor::wrapperType_Undefined);
    proc->prepareToPlay (48000.0, 512);
    proc->setPlaying (true);
    AudioBuffer<float> buf (2, 512);
    MidiBuffer midi;
    for (int i = 0; i < (int) (10.0 * 48000.0 / 512); ++i) { buf.clear(); proc->processBlock (buf, midi); }

    auto shoot = [&dir] (Component& c, const String& name)
    {
        MessageManager::getInstance()->runDispatchLoopUntil (150);
        const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile (name);
        file.deleteFile();
        FileOutputStream out (file);
        PNGImageFormat().writeImageToStream (image, out);
        std::cout << "  wrote " << file.getFullPathName() << "\n";
    };

    std::unique_ptr<AudioProcessorEditor> editor (proc->createEditor());
    auto* ed = dynamic_cast<SublyteEditor*> (editor.get());
    editor->setSize (1000, 640);
    ed->refresh();
    shoot (*editor, "ui-main.png");
    ed->openFineTune (sub::arpLayer);
    shoot (*editor, "ui-fine-tune.png");
    ed->closeFineTune();
    editor->setSize (860, 550);
    ed->refresh();
    shoot (*editor, "ui-small-main.png");
    ed->openFineTune (sub::chordsLayer);
    shoot (*editor, "ui-small-fine-tune.png");
    ed->closeFineTune();
    // the instrument panel, with two instruments off
    proc->setInstrumentOn (instrumentNamed ("Sub Hum"), false);
    proc->setInstrumentOn (instrumentNamed ("Glass Pad"), false);
    ed->showInstruments (true, false);
    ed->refresh();
    shoot (*editor, "ui-small-instruments.png");
    editor->setSize (1000, 640);
    ed->refresh();
    shoot (*editor, "ui-instruments.png");
    ed->showInstruments (false, false);

    // rules.md "Phones and tablets": a phone held sideways (iPhone 14, 844 x 390;
    // a Samsung, 780 x 360; the smallest, 640 x 360), and a tablet
    touch::mouseCountsAsTouch() = true;   // what a phone says: "press and hold", "this device"
    for (auto [w, h, name] : { std::tuple { 844, 390, "phone" }, std::tuple { 780, 360, "phone-samsung" }, std::tuple { 640, 360, "phone-small" } })
    {
        editor->setSize (w, h);
        const char* pages[] = { "loop", "layers", "mix" };
        for (int pg = 0; pg < SublyteEditor::numPages; ++pg)
        {
            ed->showPage (pg, false);
            ed->refresh();
            shoot (*editor, "ui-" + String (name) + "-" + pages[pg] + ".png");
        }
        ed->showPage (SublyteEditor::layersPage, false);
        ed->openFineTune (sub::arpLayer);
        shoot (*editor, "ui-" + String (name) + "-fine-tune.png");
        ed->closeFineTune();
        ed->showInstruments (true, false);
        ed->refresh();
        shoot (*editor, "ui-" + String (name) + "-instruments.png");
        ed->showInstruments (false, false);
        ed->showPage (SublyteEditor::loopPage, false);
    }
    editor->setSize (1180, 820);   // a tablet (also a touch screen)
    ed->refresh();
    shoot (*editor, "ui-tablet.png");
    touch::mouseCountsAsTouch() = false;

    // MIDI learn under way, and a roll waiting for the next bar (last: the roll lands later)
    editor->setSize (1000, 640);
    ed->learnMidi (ids::volume);
    proc->processBlock (buf, midi);   // the audio is running: the roll waits for its bar
    proc->rollDice();
    ed->refresh();
    shoot (*editor, "ui-midi.png");
    editor.reset();
    return 0;
}

// docs/play-store: the pictures Google Play asks for. Phone screenshots of a
// phone held sideways (800 x 400 drawn at twice the size, 1600 x 800: Play takes
// nothing longer than 2:1), the 512 x 512 icon, and the 1024 x 500 feature graphic.
int storePictures (const File& dir, const File& iconFile)
{
    const auto icon = ImageFileFormat::loadFrom (iconFile);
    if (! icon.isValid()) { std::cout << "no icon at " << iconFile.getFullPathName() << "\n"; return 1; }
    dir.createDirectory();
    auto save = [&dir] (const Image& image, const String& name)
    {
        const auto file = dir.getChildFile (name);
        file.deleteFile();
        FileOutputStream out (file);
        PNGImageFormat().writeImageToStream (image, out);
        std::cout << "  wrote " << file.getFullPathName() << " (" << image.getWidth() << " x " << image.getHeight() << ")\n";
    };

    AudioProcessor::setTypeOfNextNewPlugin (AudioProcessor::wrapperType_Standalone);
    auto proc = std::make_unique<SublyteProcessor>();
    AudioProcessor::setTypeOfNextNewPlugin (AudioProcessor::wrapperType_Undefined);
    proc->prepareToPlay (48000.0, 512);
    proc->setPlaying (true);
    AudioBuffer<float> buf (2, 512);
    MidiBuffer midi;
    for (int i = 0; i < (int) (10.0 * 48000.0 / 512); ++i) { buf.clear(); proc->processBlock (buf, midi); }

    touch::mouseCountsAsTouch() = true;   // what a phone says
    {
        std::unique_ptr<AudioProcessorEditor> editor (proc->createEditor());
        auto* ed = dynamic_cast<SublyteEditor*> (editor.get());
        editor->setSize (800, 400);
        auto shot = [&] (const String& name)
        {
            ed->refresh();
            MessageManager::getInstance()->runDispatchLoopUntil (150);
            save (editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f).convertedToFormat (Image::RGB), name);
        };
        const char* pages[] = { "loop", "layers", "mix" };
        for (int pg = 0; pg < SublyteEditor::numPages; ++pg)
        {
            ed->showPage (pg, false);
            shot ("phone-" + String (pg + 1) + "-" + pages[pg] + ".png");
        }
        ed->showInstruments (true, false);
        shot ("phone-4-instruments.png");
    }
    touch::mouseCountsAsTouch() = false;

    // Play rounds the icon's corners itself (a fifth of its size) and wants it
    // square to the edges: the app's tile, stretched to fill the square
    Rectangle<int> tile;
    for (int y = 0; y < icon.getHeight(); ++y)
        for (int x = 0; x < icon.getWidth(); ++x)
            if (icon.getPixelAt (x, y).getAlpha() > 128) tile = tile.isEmpty() ? Rectangle<int> (x, y, 1, 1) : tile.getUnion ({ x, y, 1, 1 });
    const float k = 512.0f / (float) tile.getWidth();
    Image icon512 (Image::RGB, 512, 512, true);
    {
        Graphics g (icon512);
        g.fillAll (icon.getPixelAt (tile.getCentreX(), tile.getY() + tile.getHeight() / 8));
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (icon, Rectangle<float> (-(float) tile.getX() * k, -(float) tile.getY() * k, (float) icon.getWidth() * k, (float) icon.getHeight() * k));
    }
    save (icon512, "icon-512.png");

    // the night sky of the app, its icon, its name and what it is
    Image feature (Image::RGB, 1024, 500, true);
    {
        Graphics g (feature);
        g.setGradientFill (ColourGradient (theme::bgTop, 0.0f, 0.0f, theme::bgBottom, 0.0f, 500.0f, false));
        g.fillAll();
        g.setGradientFill (ColourGradient (theme::glow.withAlpha (0.14f), 250.0f, 250.0f, theme::glow.withAlpha (0.0f), 250.0f + 600.0f, 250.0f, true));
        g.fillAll();
        Random r (7);
        for (int i = 0; i < 70; ++i)
        {
            const float x = r.nextFloat() * 1024.0f, y = r.nextFloat() * 500.0f, s = 1.0f + r.nextFloat() * 1.8f;
            g.setColour (theme::text.withAlpha (0.08f + r.nextFloat() * 0.14f));
            g.fillEllipse (x, y, s, s);
        }
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);   // an image is drawn at the last colour's opacity: a faint star's
        g.drawImage (icon, Rectangle<float> (110.0f, 120.0f, 260.0f, 260.0f));
        g.setColour (theme::text);
        g.setFont (theme::font (104.0f).withExtraKerningFactor (0.12f));
        g.drawText ("sublyte", Rectangle<float> (430.0f, 140.0f, 560.0f, 120.0f), Justification::centredLeft);
        g.setColour (theme::dim);
        g.setFont (theme::font (34.0f));
        g.drawText ("Calm chord loops to jam over", Rectangle<float> (436.0f, 268.0f, 560.0f, 50.0f), Justification::centredLeft);
    }
    save (feature, "feature-graphic.png");
    return 0;
}
} // namespace

int main (int argc, char* argv[])
{
    ScopedJuceInitialiser_GUI juceInit;
    std::cout << std::unitbuf;   // a crash shows the last check that ran

    // CLAUDE.md invariant 4: everything Sublyte keeps on this computer (the MIDI
    // assignments) goes to a folder of the tests' own, the loaded plugin's too.
    settingsDir = File::getSpecialLocation (File::tempDirectory)
                      .getChildFile ("SublyteTestHost-" + String::toHexString (Random::getSystemRandom().nextInt64()));
    settingsDir.createDirectory();
   #if JUCE_WINDOWS
    _wputenv_s (L"SUBLYTE_SETTINGS_DIR", settingsDir.getFullPathName().toWideCharPointer());
   #else
    setenv ("SUBLYTE_SETTINGS_DIR", settingsDir.getFullPathName().toRawUTF8(), 1);
   #endif
    struct Tidy { ~Tidy() { settingsDir.deleteRecursively(); } } tidy;

    const String mode = argc > 1 ? argv[1] : "";
    const String arg = argc > 2 ? argv[2] : "";

    if (mode == "--bench") return bench();
    if (mode == "--snapshot") return snapshots (File::getCurrentWorkingDirectory().getChildFile (arg.isNotEmpty() ? arg : "snapshots"));
    if (mode == "--store") return storePictures (File::getCurrentWorkingDirectory().getChildFile (arg.isNotEmpty() ? arg : "docs/play-store/pictures"),
                                                File::getCurrentWorkingDirectory().getChildFile ("assets/icon/icon.png"));
    if (mode == "--demo") return demos (File::getCurrentWorkingDirectory().getChildFile (arg.isNotEmpty() ? arg : "demos"));
    if (mode == "--phone-test")   // the fast loop for the phone layout and the widget's buttons
    {
        testPhone();
        testWidget();
        std::cout << "\n" << passes << " passed, " << failures << " failed\n";
        return failures;
    }
    if (mode == "--midi-test")   // the fast loop for MIDI control work: the dice, MIDI control, learn on screen
    {
        testDice();
        testMidiControl();
        testLearnUi();
        std::cout << "\n" << passes << " passed, " << failures << " failed\n";
        return failures;
    }
    if (mode == "--test" || mode == "--engine-test")
    {
        testGenerator();
        testPlans();
        testSamples();
        testSynths();
        testEngine();
        testSavedLoop();
        testDice();
        testMoods();
        testMidiControl();
        testLearnUi();
        testInstruments();
        testPhone();
        testWidget();
        if (mode == "--test")
        {
            if (arg.isEmpty()) check (false, "--test needs the path of the built plugin");
            else testPlugin (File::getCurrentWorkingDirectory().getChildFile (arg).getFullPathName());
        }
        std::cout << "\n" << passes << " passed, " << failures << " failed\n";
        return failures;
    }
    std::cout << "usage: SublyteTestHost --test <plugin> | --engine-test | --midi-test | --phone-test | --bench | --snapshot <dir> | --demo <dir> | --store <dir>\n";
    return 100;
}
