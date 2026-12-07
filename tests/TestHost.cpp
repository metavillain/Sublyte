// SublyteTestHost: the automated checks.
//
//   SublyteTestHost --test <Sublyte.vst3 | .component>   engine tests, then the built plugin loaded like a DAW
//   SublyteTestHost --engine-test                       engine tests only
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
            for (uint32_t seed = 1; seed <= 6; ++seed)
            {
                sub::Loop l;
                l.mood = m; l.key = (int) (seed * 5 % 12); l.numChords = 2 + (int) seed; l.barsPerChord = seed % 2 ? 2 : 4;
                l = sub::roll (l, seed);
                for (int64_t pass = 0; pass < 4; ++pass)
                {
                    sub::buildPass (l, { rate, 0.7f, 4.0 }, pass, *plan);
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
    check (problems == 0, "every note is in the right place: chord tones, the scale, the key", String (problems) + " " + firstProblem);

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
    const auto& set = SampleBank::get();
    check (! SampleBank::report().contains ("problem"), "the built-in sample set loads", SampleBank::report());
    for (int i = 0; i < sub::numSampleInstruments; ++i)
        check (set.zones[i].size() >= 10, String ("instrument has its notes: ") + sub::sampleInstrumentId (i),
               String ((int) set.zones[i].size()) + " notes");

    // Each recording plays in tune, including notes between recordings.
    struct Case { int layer, preset; std::vector<int> notes; };
    const Case cases[] = { { sub::chordsLayer, 0, { 43, 50, 57, 64, 71, 78 } },   // string section
                           { sub::melodyLayer, 0, { 58, 65, 72, 79 } },          // solo violin
                           { sub::arpLayer, 0, { 50, 62, 74 } },                 // harp
                           { sub::arpLayer, 1, { 48, 62, 75 } } };               // piano
    for (auto& c : cases)
    {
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

    // A held string note loops without a click and without fading.
    auto s = sub::resolve (sub::chordsLayer, 0, {});
    s.sampleMix = 1.0f; s.synthMix = 0.0f; s.movement = 0.0f;
    // The recording swells as it is bowed, so compare whole loop lengths.
    const auto x = renderVoice (s, 62, 14.0);
    const auto* zone = set.zoneFor (sub::stringsSample, 62.0f);
    const double loopSeconds = zone != nullptr ? (double) (zone->loopEnd - zone->loopStart) / zone->sampleRate : 1.0;
    const double span = loopSeconds * std::floor (4.0 / loopSeconds);
    const double early = rmsDb (x, 48000.0, 1.5, 1.5 + span), late = rmsDb (x, 48000.0, 13.5 - span, 13.5);
    check (std::abs (early - late) < 1.0, "a held recording keeps its level through the loop",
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
    check (ratio < 10.0, "no clicks where a recording loops", "largest step " + String (ratio, 1) + "x the usual");
}

void testSynths()
{
    section ("Synth sounds");
    struct Case { int layer, preset, note; double tolerance; bool inharmonic; };
    const Case cases[] = { { sub::chordsLayer, 5, 57, 8.0, false },     // blank synth (saw)
                           { sub::arpLayer, 4, 64, 12.0, false },       // soft pluck
                           { sub::arpLayer, 2, 64, 35.0, false },       // biwa: the sawari bends it a little
                           { sub::arpLayer, 3, 72, 5.0, true } };       // glass bells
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
                     "Chords volume", "Drone sound", "Arpeggio on", "Melody real/synth" })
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
    struct Demo { const char* file; int mood; uint32_t seed; int sounds[sub::numLayers]; };
    const Demo list[] = {
        { "demo-calm.wav",    0, 101, { 0, 0, 0, 0 } },
        { "demo-hopeful.wav", 1, 102, { 0, 0, 1, 0 } },
        { "demo-dreamy.wav",  2, 103, { 2, 1, 3, 1 } },
        { "demo-wistful.wav", 3, 104, { 0, 0, 0, 0 } },
        { "demo-dark.wav",    4, 105, { 1, 1, 2, 0 } },
        { "demo-biwa.wav",    3, 106, { 1, 0, 2, 2 } },
    };
    for (auto& d : list)
    {
        auto rig = std::make_unique<Rig>();
        sub::Loop l;
        l.mood = d.mood;
        rig->loop = sub::roll (l, d.seed);
        for (int k = 0; k < sub::numLayers; ++k) rig->params.layers[k].preset = d.sounds[k];
        rig->transport.bpm = 70.0;
        rig->transport.playing = true;
        rig->render (55.0);
        const auto path = dir.getChildFile (d.file);
        writeWav (path, rig->L, rig->R, rig->sr);
        StringArray chords;
        for (int i = 0; i < rig->loop.numChords; ++i) chords.add (sub::chordName (rig->loop, rig->loop.chords[(size_t) i]));
        std::cout << "  wrote " << path.getFullPathName() << "  (" << sub::keyName (rig->loop) << ": "
                  << chords.joinIntoString (" ") << ")\n";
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
    editor.reset();
    return 0;
}
} // namespace

int main (int argc, char* argv[])
{
    ScopedJuceInitialiser_GUI juceInit;
    const String mode = argc > 1 ? argv[1] : "";
    const String arg = argc > 2 ? argv[2] : "";

    if (mode == "--bench") return bench();
    if (mode == "--snapshot") return snapshots (File::getCurrentWorkingDirectory().getChildFile (arg.isNotEmpty() ? arg : "snapshots"));
    if (mode == "--demo") return demos (File::getCurrentWorkingDirectory().getChildFile (arg.isNotEmpty() ? arg : "demos"));
    if (mode == "--test" || mode == "--engine-test")
    {
        testGenerator();
        testPlans();
        testSamples();
        testSynths();
        testEngine();
        testSavedLoop();
        testDice();
        if (mode == "--test")
        {
            if (arg.isEmpty()) check (false, "--test needs the path of the built plugin");
            else testPlugin (File::getCurrentWorkingDirectory().getChildFile (arg).getFullPathName());
        }
        std::cout << "\n" << passes << " passed, " << failures << " failed\n";
        return failures;
    }
    std::cout << "usage: SublyteTestHost --test <plugin> | --engine-test | --bench | --snapshot <dir> | --demo <dir>\n";
    return 100;
}
