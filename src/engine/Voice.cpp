#include "Voice.h"

#include <algorithm>
#include <cmath>

namespace sub
{
namespace
{
constexpr int ksSize = 8192;           // power of two: lowest pluck ~6 Hz at 48 kHz
constexpr int ksMask = ksSize - 1;
constexpr int controlInterval = 16;    // samples between pitch / filter updates

// Level trims so a recording and its synth partner sit at a similar loudness
// (the recordings are levelled to about -20 dBFS by SampleBuilder).
constexpr float padTrim = 0.28f;
constexpr float pluckTrim = 0.55f;
constexpr float bellTrim = 0.45f;

// A plucked recording is levelled over its first 0.4 s. The đàn tranh's steel
// strings ring on far longer than the harp's, so over a whole note it sat 3 dB
// above the harp and 11 dB above its synth partner.
float recordingTrim (int sample) { return sample == danTranhSample ? 0.7f : 1.0f; }

// The sitar (PLACEHOLDER numbers, design.md #12: waiting for the owner's ears):
// how far its bridge shortens the string, how strongly the played string drives
// the sympathetic ones, their damping, and how much of them is heard.
constexpr float sitarBridge = 0.06f;
constexpr float sympCoupling = 0.004f;
constexpr float sympDamp = 0.3f;
constexpr float sympathyMix = 0.5f;

float panLeft (float p)  { return std::cos ((p + 1.0f) * pi * 0.25f) * 1.41421356f; }
float panRight (float p) { return std::sin ((p + 1.0f) * pi * 0.25f) * 1.41421356f; }

float hermite (float x0, float x1, float x2, float x3, float f)
{
    const float c1 = 0.5f * (x2 - x0);
    const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * f + c2) * f + c1) * f + x1;
}
} // namespace

void Voice::prepare (float sampleRate)
{
    sr = sampleRate;
    ks.assign ((size_t) ksSize, 0.0f);
    symp.assign ((size_t) (numSympathetic * sympSize), 0.0f);
    active = false;
    note = -1;
}

void Voice::start (int n, float velocity, const SoundSettings* s, const SampleSet* samples, uint32_t seed)
{
    settings = s;
    note = n;
    active = true;
    ageSeconds = 0.0f;
    controlCounter = 0;
    noise.state = seed | 1u;

    const float playNote = (float) n + 12.0f * (float) s->octave;
    baseHz = midiToHz (playNote);
    velocityGain = 0.35f + 0.65f * std::clamp (velocity, 0.0f, 1.0f);
    pan = std::clamp ((playNote - 64.0f) / 24.0f * s->width * 0.6f, -0.8f, 0.8f);

    // recording
    zone = (s->sampleMix > 0.0f && samples != nullptr) ? samples->zoneFor (s->sample, playNote) : nullptr;
    sampleDone = zone == nullptr || zone->length < 4;
    samplePos = 0.0;
    sampleStep = zone != nullptr ? std::exp2 ((playNote - zone->pitch) / 12.0) * zone->sampleRate / sr : 1.0;
    sampleFilterL.reset();
    sampleFilterR.reset();

    // pad
    const int u = std::clamp (s->unison, 1, maxUnison);
    for (int i = 0; i < u; ++i)
    {
        const float t = u > 1 ? (float) i / (float) (u - 1) * 2.0f - 1.0f : 0.0f;
        detuneRatio[i] = std::exp2 (t * s->detune / 1200.0f);
        unisonPan[i] = t;
        phases[i] = 0.5f * (noise.next() + 1.0f);
    }
    padFilterL.reset();
    padFilterR.reset();
    airFilter.reset();

    // pluck: a burst of filtered noise, plucked about a seventh of the way along
    const bool plucked = s->synth == SynthKind::pluck || s->synth == SynthKind::sitar;
    if (plucked && s->synthMix > 0.0f)
    {
        ksPeriod = std::min ((float) (ksSize - 8), sr / baseHz);
        const int len = (int) std::ceil (ksPeriod);
        const float smooth = 0.75f - 0.7f * s->tone;
        float lp = 0.0f, peak = 1.0e-6f;
        for (int i = 0; i < len; ++i)
        {
            lp += (noise.next() - lp) * (1.0f - smooth);
            ks[(size_t) i] = lp;
        }
        const int pick = std::max (1, (int) (len * 0.14f));
        for (int i = len - 1; i >= pick; --i)
            ks[(size_t) i] -= 0.8f * ks[(size_t) (i - pick)];
        for (int i = 0; i < len; ++i) peak = std::max (peak, std::abs (ks[(size_t) i]));
        for (int i = 0; i < len; ++i) ks[(size_t) i] /= peak;
        for (int i = len; i < ksSize; ++i) ks[(size_t) i] = 0.0f;
        ksWrite = len;
        ksPrev = 0.0f;
        ksLoopGain = std::exp (-6.9078f / (baseHz * std::max (0.2f, s->decay)));
        ksDamp = 0.5f - 0.42f * s->tone;
        dcX = dcY = 0.0f;
        bodyLow.set (190.0f, 2.0f, sr);
        bodyHigh.set (420.0f, 2.5f, sr);
        bodyLow.reset();
        bodyHigh.reset();
    }

    // sitar: three silent strings an octave, a twelfth and two octaves up,
    // which the played string sets ringing; they ring on a little longer
    if (s->synth == SynthKind::sitar && s->synthMix > 0.0f)
    {
        const float ratios[numSympathetic] = { 2.0f, 3.0f, 4.0f };
        for (int i = 0; i < numSympathetic; ++i)
        {
            sympPeriod[i] = std::min ((float) (sympSize - 8), sr / (baseHz * ratios[i]));
            sympPrev[i] = 0.0f;
        }
        std::fill (symp.begin(), symp.end(), 0.0f);
        sympWrite = 0;
        sympGain = std::exp (-6.9078f / (baseHz * 2.0f * std::max (0.2f, s->decay * 1.5f)));
    }

    // bell
    bellCarrier = bellMod = 0.0f;
    bellIndex = (0.8f + s->shape * 3.0f) * (0.5f + s->tone);
    bellIndexDecay = std::exp (-1.0f / (sr * (0.15f + s->decay * 0.15f)));

    vibPhase = 0.5f * (noise.next() + 1.0f);
    driftPhase = 0.5f * (noise.next() + 1.0f);
    driftRate = 0.07f + 0.04f * (noise.next() + 1.0f);

    env.start (sr, s->attack, s->decay, s->sustain, s->release);
}

void Voice::release()
{
    if (! active) return;
    env.setRelease (sr, settings->release);
    env.noteOff();
}

void Voice::renderPad (float& l, float& r, float pitchRatio)
{
    const auto& s = *settings;
    const int u = std::clamp (s.unison, 1, maxUnison);
    const float dt = baseHz * pitchRatio / sr;
    const float norm = 1.0f / std::sqrt ((float) u);
    float sl = 0.0f, srr = 0.0f;
    for (int i = 0; i < u; ++i)
    {
        const float step = dt * detuneRatio[i];
        phases[i] += step;
        if (phases[i] >= 1.0f) phases[i] -= 1.0f;
        const float o = morphOsc (phases[i], step, s.shape);
        const float p = std::clamp (pan + unisonPan[i] * s.width * 0.7f, -1.0f, 1.0f);
        sl += o * (1.0f - p) * 0.5f;
        srr += o * (1.0f + p) * 0.5f;
    }
    sl *= norm * 1.41421356f;
    srr *= norm * 1.41421356f;
    if (s.air > 0.0f)
    {
        float band = 0.0f;
        airFilter.process (noise.next(), &band);
        sl += band * s.air * 0.9f;
        srr += band * s.air * 0.9f;
    }
    l = padFilterL.process (sl);
    r = padFilterR.process (srr);
}

float Voice::renderPluck (float pitchRatio)
{
    const auto& s = *settings;
    float d = ksPeriod / pitchRatio - ksDamp;
    // sawari: the string touches the biwa's curved bridge on one side of its
    // swing, which shortens it for that moment: a bright, buzzing sustain. The
    // sitar's bridge (jawari) is broader, so it buzzes more.
    const float bridge = s.synth == SynthKind::sitar ? sitarBridge : 0.025f;
    d *= 1.0f - s.shape * bridge * std::clamp (std::max (0.0f, ksPrev) * 4.0f, 0.0f, 1.0f);
    const float rp = (float) ksWrite - d;
    const int i0 = (int) std::floor (rp);
    const float frac = rp - (float) i0;
    const float y = ks[(size_t) (i0 & ksMask)] * (1.0f - frac) + ks[(size_t) ((i0 + 1) & ksMask)] * frac;
    const float filtered = y + (ksPrev - y) * ksDamp;
    ksPrev = y;
    ks[(size_t) (ksWrite & ksMask)] = filtered * ksLoopGain;
    ++ksWrite;

    dcY = y - dcX + 0.995f * dcY;
    dcX = y;
    float low = 0.0f, high = 0.0f;
    bodyLow.process (dcY, &low);
    bodyHigh.process (dcY, &high);
    return dcY + 0.25f * low + 0.15f * high;
}

float Voice::renderSympathetic (float in)
{
    constexpr int mask = sympSize - 1;
    float out = 0.0f;
    for (int i = 0; i < numSympathetic; ++i)
    {
        float* line = symp.data() + i * sympSize;
        const float rp = (float) sympWrite - (sympPeriod[i] - sympDamp);
        const int i0 = (int) std::floor (rp);
        const float frac = rp - (float) i0;
        const float y = line[i0 & mask] * (1.0f - frac) + line[(i0 + 1) & mask] * frac;
        const float filtered = y + (sympPrev[i] - y) * sympDamp;
        sympPrev[i] = y;
        line[sympWrite & mask] = filtered * sympGain + in * sympCoupling;
        out += y;
    }
    ++sympWrite;
    return out;
}

float Voice::renderBell (float pitchRatio)
{
    const auto& s = *settings;
    const float fc = baseHz * pitchRatio;
    bellCarrier += fc / sr;
    if (bellCarrier >= 1.0f) bellCarrier -= 1.0f;
    bellMod += fc * s.ratio / sr;
    if (bellMod >= 1.0f) bellMod -= 1.0f;
    const float m = fastSin (bellMod) * bellIndex;
    bellIndex *= bellIndexDecay;
    return fastSin (bellCarrier + m * (1.0f / twoPi));
}

void Voice::render (float* L, float* R, int n)
{
    if (! active) return;
    const auto& s = *settings;
    const bool useSample = ! sampleDone && s.sampleMix > 0.0f && zone != nullptr;
    const bool useSynth = s.synth != SynthKind::none && s.synthMix > 0.0f;
    const float gain = velocityGain * s.gain;
    const float sampleLevel = s.sampleMix * recordingTrim (s.sample);

    float pitchRatio = 1.0f, samplePitchRatio = 1.0f;
    float gl = panLeft (pan), gr = panRight (pan);
    const float sampleWidth = std::min (1.0f, s.width * 1.4f);

    for (int i = 0; i < n; ++i)
    {
        if (controlCounter-- <= 0)
        {
            controlCounter = controlInterval;
            const float dtc = (float) controlInterval / sr;
            ageSeconds += dtc;
            vibPhase += 4.6f * dtc;
            if (vibPhase >= 1.0f) vibPhase -= 1.0f;
            driftPhase += driftRate * dtc;
            if (driftPhase >= 1.0f) driftPhase -= 1.0f;
            const float fadeIn = std::min (1.0f, ageSeconds / 0.6f);
            const float vib = s.movement * 0.18f * fadeIn * fastSin (vibPhase);
            const float drift = s.movement * 0.06f * fastSin (driftPhase);
            pitchRatio = std::exp2 ((vib + drift) / 12.0f);
            samplePitchRatio = std::exp2 ((vib * 0.3f + drift) / 12.0f);

            const float keyTrack = std::sqrt (baseHz / 261.6f);
            const float cutoff = 220.0f * std::exp2 (s.tone * 6.5f) * keyTrack;
            padFilterL.set (cutoff, 0.7f, sr);
            padFilterR.set (cutoff, 0.7f, sr);
            airFilter.set (std::clamp (baseHz * 6.0f, 1500.0f, 9000.0f), 1.2f, sr);
            if (s.sampleDarken > 0.01f)
            {
                const float dark = 20000.0f * std::exp2 (-s.sampleDarken * 5.0f);
                sampleFilterL.set (dark, 0.7f, sr);
                sampleFilterR.set (dark, 0.7f, sr);
            }
            gl = panLeft (pan);
            gr = panRight (pan);
        }

        const float e = env.next();
        if (env.stage == Envelope::idle) { active = false; break; }

        float l = 0.0f, r = 0.0f;
        if (useSample && ! sampleDone)
        {
            const auto& z = *zone;
            const int i1 = (int) samplePos;
            const float f = (float) (samplePos - i1);
            auto at = [&z] (const std::vector<int16_t>& d, int k)
            {
                if (z.loops()) { while (k >= z.loopEnd) k -= z.loopEnd - z.loopStart; }
                else if (k >= z.length) k = z.length - 1;
                return (float) d[(size_t) std::max (0, k)] * SampleZone::toFloat;
            };
            float sl = hermite (at (z.left, i1 - 1), at (z.left, i1), at (z.left, i1 + 1), at (z.left, i1 + 2), f);
            float sr2 = hermite (at (z.right, i1 - 1), at (z.right, i1), at (z.right, i1 + 1), at (z.right, i1 + 2), f);
            if (s.sampleDarken > 0.01f) { sl = sampleFilterL.process (sl); sr2 = sampleFilterR.process (sr2); }
            const float mid = 0.5f * (sl + sr2), side = 0.5f * (sl - sr2) * sampleWidth;
            l += (mid + side) * gl * sampleLevel;
            r += (mid - side) * gr * sampleLevel;

            samplePos += sampleStep * samplePitchRatio;
            if (z.loops())
            {
                while (samplePos >= z.loopEnd) samplePos -= z.loopEnd - z.loopStart;
            }
            else if (samplePos >= z.length - 1)
            {
                sampleDone = true;
            }
        }

        if (useSynth)
        {
            switch (s.synth)
            {
                case SynthKind::pad:
                {
                    float pl = 0.0f, pr = 0.0f;
                    renderPad (pl, pr, pitchRatio);
                    l += pl * padTrim * s.synthMix;
                    r += pr * padTrim * s.synthMix;
                    break;
                }
                case SynthKind::pluck:
                {
                    const float o = renderPluck (pitchRatio) * pluckTrim * s.synthMix;
                    l += o * gl;
                    r += o * gr;
                    break;
                }
                case SynthKind::bell:
                {
                    const float o = renderBell (pitchRatio) * bellTrim * s.synthMix;
                    l += o * gl;
                    r += o * gr;
                    break;
                }
                case SynthKind::sitar:
                {
                    const float played = renderPluck (pitchRatio);
                    const float o = (played + sympathyMix * renderSympathetic (dcY)) * pluckTrim * s.synthMix;
                    l += o * gl;
                    r += o * gr;
                    break;
                }
                case SynthKind::none:
                default: break;
            }
        }

        L[i] += l * e * gain;
        R[i] += r * e * gain;
    }

    // A note whose recording has ended and whose synth has rung out is done,
    // even if nobody let go of the key.
    // (A pad sustains until released; a bell ends with its envelope.)
    const bool sampleFinished = ! useSample || sampleDone;
    const bool synthFinished = ! useSynth || (s.synth == SynthKind::pluck && ageSeconds > s.decay * 1.3f)
                               || (s.synth == SynthKind::sitar && ageSeconds > s.decay * 1.8f);
    if (active && sampleFinished && synthFinished)
        active = false;
}
} // namespace sub
