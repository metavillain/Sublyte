#include "Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace sub
{
namespace
{
const int poolSizes[numLayers] = { 32, 6, 24, 8 };
constexpr int livePoolSize = 24;
// Starting balance between the layers (each layer's volume knob scales these).
const float layerTrim[numLayers] = { 0.75f, 0.6f, 0.5f, 0.6f };
constexpr double tieEpsilon = 1.0e-6;
constexpr double jumpTolerance = 0.01;   // beats: more than this from where we expected = the DAW jumped

float softClip (float x)
{
    const float a = std::abs (x);
    if (a <= 0.8f) return x;
    const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f);
    return x < 0.0f ? -y : y;
}
} // namespace

Knobs withMoodKnobs (const Knobs& knobs, const EngineParams& p)
{
    auto shift = [] (float knob, float moodKnob) { return std::clamp (knob + (moodKnob - 0.5f), 0.0f, 1.0f); };
    Knobs k = knobs;
    k.tone = shift (k.tone, p.brightness);
    k.attack = shift (k.attack, p.softness);
    k.release = shift (k.release, p.softness);
    k.movement = shift (k.movement, p.motion);
    return k;
}

Engine::Engine()
{
    for (auto& p : plans) p.pass = -1;
}

void Engine::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock = std::max (16, maxBlockSize);

    for (int l = 0; l < numLayers; ++l)
    {
        pools[l].assign ((size_t) poolSizes[l], Voice {});
        for (auto& v : pools[l]) v.prepare ((float) sr);
        busL[l].assign ((size_t) maxBlock, 0.0f);
        busR[l].assign ((size_t) maxBlock, 0.0f);
        layerGain[l].prepare (sr, 0.05f);
        layerGain[l].reset (0.0f);
        chaseLayer[l] = false;
    }
    live.assign ((size_t) livePoolSize, Voice {});
    for (auto& v : live) v.prepare ((float) sr);
    for (auto* b : { &liveL, &liveR, &sendL, &sendR, &wetL, &wetR })
        b->assign ((size_t) maxBlock, 0.0f);

    liveGain.prepare (sr, 0.05f);
    liveGain.reset (0.0f);
    spaceGain.prepare (sr, 0.1f);
    masterGain.prepare (sr, 0.05f);
    reverb.prepare ((float) sr);
    reverb.setSize (params.spaceSize);
    // The space and volume start where the first block's settings put them,
    // not where the last run (or the engine's own defaults) left them.
    snapGains = true;

    // CLAUDE.md invariant 3: everything that outlives a run is reset here.
    for (auto& a : actives) a = Active {};
    for (int i = 0; i < 128; ++i) liveHeld[i] = liveSustained[i] = false;
    sustainPedal = false;
    numActions = 0;
    voiceOrder = 0;
    voiceSeed = 1;   // the same notes sound the same on every run
    wasPlaying = false;
    expectedBeat = 0.0;
    lastBeatsPerBar = 4.0;
    plansDirty = loopDirty = true;
    invalidatePlans();
    status.chord = -1;
    status.playing = false;
    status.pass = -1;
    for (auto& level : status.layerLevel) level = 0.0f;
}

void Engine::setLoop (const Loop& l)
{
    if (l != loop)
    {
        loop = l;
        plansDirty = true;
        loopDirty = true;
    }
}

void Engine::setParams (const EngineParams& p)
{
    bool wasOn[numLayers];
    for (int l = 0; l < numLayers; ++l) wasOn[l] = params.layers[l].on;
    params = p;

    if (plan.arpRate != p.arpRate || plan.variation != p.variation || plan.density != p.density)
    {
        plan.arpRate = p.arpRate;
        plan.variation = p.variation;
        plan.density = p.density;
        plansDirty = true;
    }
    for (int l = 0; l < numLayers; ++l)
    {
        layerSound[l] = resolve (l, p.layers[l].preset, withMoodKnobs (p.layers[l].knobs, p));
        if (wasOn[l] && ! p.layers[l].on) releaseSequenced (l);
        if (! wasOn[l] && p.layers[l].on) chaseLayer[l] = true;
    }
    reverb.setSize (p.spaceSize);
}

void Engine::invalidatePlans()
{
    for (auto& p : plans) p.pass = -1;
}

const PassPlan& Engine::planFor (int64_t pass)
{
    for (auto& p : plans)
        if (p.pass == pass) return p;
    auto distance = [pass] (const PassPlan& p) { return p.pass < 0 ? INT64_MAX : std::llabs (p.pass - pass); };
    PassPlan& victim = distance (plans[0]) >= distance (plans[1]) ? plans[0] : plans[1];
    buildPass (loop, plan, pass, victim);
    return victim;
}

int Engine::newActive (int layer, int note, double end, float velocity)
{
    for (int i = 0; i < maxActive; ++i)
    {
        if (actives[i].used) continue;
        auto& a = actives[i];
        const uint32_t gen = a.gen + 1;
        a = Active {};
        a.used = true;
        a.layer = (uint8_t) layer;
        a.note = (uint8_t) note;
        a.end = end;
        a.velocity = velocity;
        a.gen = gen;
        return i;
    }
    return -1;
}

void Engine::addAction (const Action& a)
{
    if (numActions < maxActions) actions[numActions++] = a;
}

Voice* Engine::allocate (std::vector<Voice>& pool)
{
    Voice* best = nullptr;
    for (auto& v : pool)
        if (! v.isActive()) return &v;
    for (auto& v : pool)   // the quietest note that is already fading
        if (v.isReleasing() && (best == nullptr || v.level() < best->level())) best = &v;
    if (best != nullptr) return best;
    for (auto& v : pool)   // else the oldest
        if (best == nullptr || v.order < best->order) best = &v;
    return best;
}

void Engine::startActive (Active& a)
{
    Voice* v = allocate (pools[a.layer]);
    if (v == nullptr) { a.used = false; return; }
    v->order = ++voiceOrder;
    v->start (a.note, a.velocity, &layerSound[a.layer], sampleSet, ++voiceSeed);
    a.voice = v;
    a.order = v->order;
    a.started = true;
}

void Engine::releaseSequenced (int onlyLayer)
{
    for (auto& a : actives)
    {
        if (! a.used || (onlyLayer >= 0 && a.layer != onlyLayer)) continue;
        if (a.started && a.voice != nullptr && a.voice->order == a.order) a.voice->release();
        a.used = false;
    }
}

void Engine::allNotesOff()
{
    releaseSequenced (-1);
    for (auto& v : live) v.release();
    for (int i = 0; i < 128; ++i) liveHeld[i] = liveSustained[i] = false;
    sustainPedal = false;
}

int Engine::activeVoiceCount() const
{
    int n = 0;
    for (auto& pool : pools)
        for (auto& v : pool) n += v.isActive() ? 1 : 0;
    for (auto& v : live) n += v.isActive() ? 1 : 0;
    return n;
}

void Engine::chase (double beat, int onlyLayer)
{
    if (beat < 0.0) return;
    const double len = loopLengthBeats (loop, plan.beatsPerBar);
    const auto pass = (int64_t) std::floor (beat / len);
    const auto& p = planFor (pass);
    const double local = beat - (double) pass * len;
    for (int i = 0; i < p.count; ++i)
    {
        const auto& e = p.events[(size_t) i];
        if (onlyLayer >= 0 && e.layer != onlyLayer) continue;
        if (e.layer == arpLayer || ! params.layers[e.layer].on) continue;
        if (e.start <= local + 1.0e-9 && e.end - local > 0.25)
        {
            const int idx = newActive (e.layer, e.note, (double) pass * len + e.end, e.velocity * 0.9f);
            if (idx >= 0) addAction ({ 0, Action::startActive, idx, 0.0f, actives[idx].gen });
        }
    }
}

void Engine::scheduleSequence (const Transport& t, int n)
{
    const double bpb = t.beatsPerBar > 0.0 ? t.beatsPerBar : 4.0;
    if (bpb != plan.beatsPerBar)
    {
        plan.beatsPerBar = bpb;
        invalidatePlans();
        loopDirty = true;
    }
    const double len = loopLengthBeats (loop, bpb);
    const double bps = std::clamp (t.bpm, 20.0, 400.0) / 60.0 / sr;
    const double b0 = t.ppq, b1 = b0 + n * bps;
    const bool jumped = ! wasPlaying || std::abs (b0 - expectedBeat) > jumpTolerance || loopDirty;
    const double from = jumped ? b0 : expectedBeat;
    expectedBeat = b1;

    if (jumped)
    {
        releaseSequenced (-1);
        chase (b0, -1);
        loopDirty = false;
        for (auto& c : chaseLayer) c = false;
    }
    else
    {
        for (int l = 0; l < numLayers; ++l)
            if (chaseLayer[l]) { chase (b0, l); chaseLayer[l] = false; }
    }

    if (b1 > 0.0)
    {
        auto offsetOf = [b0, bps, n] (double beat)
        { return std::clamp ((int) std::floor ((beat - b0) / bps), 0, n - 1); };

        const auto p0 = (int64_t) std::floor (std::max (0.0, from) / len);
        const auto p1 = (int64_t) std::floor (b1 / len);
        for (int64_t pass = p0; pass <= p1; ++pass)
        {
            const auto& p = planFor (pass);
            const double base = (double) pass * len;
            for (int i = 0; i < p.count; ++i)
            {
                const auto& e = p.events[(size_t) i];
                const double at = base + e.start;
                if (at >= b1 || at < from || (jumped && at <= b0) || at < 0.0) continue;
                if (! params.layers[e.layer].on) continue;

                // A note that starts the instant the same note ends just keeps
                // sounding: held chord tones, and the drone across passes.
                bool tied = false;
                for (auto& a : actives)
                    if (a.used && a.layer == e.layer && a.note == e.note && std::abs (a.end - at) < tieEpsilon)
                    {
                        a.end = base + e.end;
                        tied = true;
                        break;
                    }
                if (tied) continue;

                const int idx = newActive (e.layer, e.note, base + e.end, e.velocity);
                if (idx >= 0) addAction ({ offsetOf (at), Action::startActive, idx, 0.0f, actives[idx].gen });
            }
        }

        for (int i = 0; i < maxActive; ++i)
            if (actives[i].used && actives[i].end < b1 - 1.0e-9)
                addAction ({ offsetOf (actives[i].end), Action::releaseActive, i, 0.0f, actives[i].gen });
    }

    // what the screen shows
    if (b0 >= 0.0)
    {
        const double local = std::fmod (b0, len);
        const double chordLen = len / std::max (1, loop.numChords);
        status.chord = std::clamp ((int) (local / chordLen), 0, loop.numChords - 1);
        status.chordProgress = (float) (std::fmod (local, chordLen) / chordLen);
        status.loopProgress = (float) (local / len);
        status.pass = (int64_t) std::floor (b0 / len);
    }
    else
    {
        status.chord = -1;
    }
}

void Engine::apply (const Action& a)
{
    switch (a.kind)
    {
        case Action::startActive:
        {
            auto& ac = actives[a.index];
            if (ac.used && ! ac.started && ac.gen == a.gen) startActive (ac);
            break;
        }
        case Action::releaseActive:
        {
            auto& ac = actives[a.index];
            if (ac.used && ac.gen == a.gen)
            {
                if (ac.started && ac.voice != nullptr && ac.voice->order == ac.order) ac.voice->release();
                ac.used = false;
            }
            break;
        }
        case Action::liveOn:
        {
            for (auto& v : live)
                if (v.isActive() && v.note == a.index && ! v.isReleasing()) v.release();
            if (Voice* v = allocate (live))
            {
                v->order = ++voiceOrder;
                v->start (a.index, a.velocity, &layerSound[chordsLayer], sampleSet, ++voiceSeed);
            }
            liveHeld[a.index] = true;
            liveSustained[a.index] = false;
            break;
        }
        case Action::liveOff:
            liveHeld[a.index] = false;
            if (sustainPedal) { liveSustained[a.index] = true; break; }
            for (auto& v : live)
                if (v.isActive() && v.note == a.index && ! v.isReleasing()) v.release();
            break;
        case Action::liveSustain:
            sustainPedal = true;
            break;
        case Action::liveRelease:
            sustainPedal = false;
            for (int k = 0; k < 128; ++k)
                if (liveSustained[k])
                {
                    liveSustained[k] = false;
                    for (auto& v : live)
                        if (v.isActive() && v.note == k && ! v.isReleasing()) v.release();
                }
            break;
        case Action::liveAllOff:
            for (auto& v : live) v.release();
            for (int k = 0; k < 128; ++k) liveHeld[k] = liveSustained[k] = false;
            sustainPedal = false;
            break;
        default: break;
    }
}

void Engine::renderVoices (int from, int to)
{
    const int len = to - from;
    if (len <= 0) return;
    for (int l = 0; l < numLayers; ++l)
        for (auto& v : pools[l])
            if (v.isActive()) v.render (busL[l].data() + from, busR[l].data() + from, len);
    for (auto& v : live)
        if (v.isActive()) v.render (liveL.data() + from, liveR.data() + from, len);
}

void Engine::process (float* L, float* R, int n, const Transport& transport, const MidiNote* midi, int numMidi)
{
    Transport t = transport;
    int done = 0;
    while (done < n)
    {
        const int len = std::min (maxBlock, n - done);
        processChunk (L + done, R + done, len, t, midi, numMidi, done);
        t.ppq += len * std::clamp (t.bpm, 20.0, 400.0) / 60.0 / sr;
        done += len;
    }
}

void Engine::processChunk (float* L, float* R, int n, const Transport& t, const MidiNote* midi, int numMidi, int midiBase)
{
    numActions = 0;
    for (int l = 0; l < numLayers; ++l)
    {
        std::fill_n (busL[l].data(), n, 0.0f);
        std::fill_n (busR[l].data(), n, 0.0f);
    }
    std::fill_n (liveL.data(), n, 0.0f);
    std::fill_n (liveR.data(), n, 0.0f);

    if (plansDirty)
    {
        invalidatePlans();
        plansDirty = false;
    }

    if (t.playing)
        scheduleSequence (t, n);
    else if (wasPlaying)
        releaseSequenced (-1);
    if (! t.playing)
    {
        status.chord = -1;
        for (auto& c : chaseLayer) c = false;
    }
    wasPlaying = t.playing;
    status.playing = t.playing;

    for (int i = 0; i < numMidi; ++i)
    {
        const auto& m = midi[i];
        if (m.offset < midiBase || m.offset >= midiBase + n) continue;
        Action a;
        a.offset = m.offset - midiBase;
        a.index = m.note & 127;
        a.velocity = m.velocity;
        switch (m.kind)
        {
            case MidiNote::noteOn:     a.kind = Action::liveOn; break;
            case MidiNote::noteOff:    a.kind = Action::liveOff; break;
            case MidiNote::sustainOn:  a.kind = Action::liveSustain; break;
            case MidiNote::sustainOff: a.kind = Action::liveRelease; break;
            case MidiNote::allOff:
            default:                   a.kind = Action::liveAllOff; break;
        }
        addAction (a);
    }

    // in time order; equal times keep the order they were added (insertion sort
    // is stable and allocates nothing)
    for (int i = 1; i < numActions; ++i)
    {
        const Action a = actions[i];
        int j = i - 1;
        while (j >= 0 && actions[j].offset > a.offset) { actions[j + 1] = actions[j]; --j; }
        actions[j + 1] = a;
    }

    int pos = 0;
    for (int i = 0; i < numActions; ++i)
    {
        if (actions[i].offset > pos)
        {
            renderVoices (pos, actions[i].offset);
            pos = actions[i].offset;
        }
        apply (actions[i]);
    }
    renderVoices (pos, n);

    // mix: each layer at its volume, a share of each into the reverb
    for (int l = 0; l < numLayers; ++l)
        layerGain[l].target = params.layers[l].on ? std::clamp (params.layers[l].level, 0.0f, 1.0f) * layerTrim[l] : 0.0f;
    liveGain.target = 0.8f * layerTrim[chordsLayer];
    spaceGain.target = std::clamp (params.space, 0.0f, 1.0f) * 1.3f;
    const float vol = std::clamp (params.volume, 0.0f, 1.0f);
    masterGain.target = vol * vol * 1.5f;
    if (snapGains)
    {
        snapGains = false;
        spaceGain.reset (spaceGain.target);
        masterGain.reset (masterGain.target);
    }

    float layerPeak[numLayers] = {};
    for (int i = 0; i < n; ++i)
    {
        float dl = 0.0f, dr = 0.0f, sl = 0.0f, srr = 0.0f;
        for (int l = 0; l < numLayers; ++l)
        {
            const float g = layerGain[l].next();
            const float bl = busL[l][(size_t) i] * g, br = busR[l][(size_t) i] * g;
            layerPeak[l] = std::max (layerPeak[l], std::max (std::abs (bl), std::abs (br)));
            dl += bl;
            dr += br;
            sl += bl * layerSound[l].send;
            srr += br * layerSound[l].send;
        }
        const float lg = liveGain.next();
        const float ll = liveL[(size_t) i] * lg, lr = liveR[(size_t) i] * lg;
        dl += ll;
        dr += lr;
        sl += ll * layerSound[chordsLayer].send;
        srr += lr * layerSound[chordsLayer].send;
        L[i] = dl;
        R[i] = dr;
        sendL[(size_t) i] = sl;
        sendR[(size_t) i] = srr;
    }

    for (int l = 0; l < numLayers; ++l) status.layerLevel[l].store (layerPeak[l], std::memory_order_relaxed);

    reverb.process (sendL.data(), sendR.data(), wetL.data(), wetR.data(), n);

    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float sg = spaceGain.next(), mg = masterGain.next();
        L[i] = softClip ((L[i] + wetL[(size_t) i] * sg) * mg);
        R[i] = softClip ((R[i] + wetR[(size_t) i] * sg) * mg);
        peak = std::max (peak, std::max (std::abs (L[i]), std::abs (R[i])));
    }
    status.peak = peak;
}
} // namespace sub
