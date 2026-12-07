#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sub
{
constexpr float pi = 3.14159265358979f;
constexpr float twoPi = 6.28318530717959f;

inline float midiToHz (float note) { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }

// One-pole smoother for parameters (no zipper noise).
struct Smoothed
{
    float current = 0.0f, target = 0.0f, coef = 0.0f;
    void prepare (double sr, float seconds) { coef = std::exp (-1.0f / (float) (sr * seconds)); }
    void reset (float v) { current = target = v; }
    float next() { current = target + (current - target) * coef; return current; }
};

// Zero-delay-feedback state variable filter (Simper / Cytomic).
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f, g = 0.0f, k = 1.4f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

    void set (float hz, float q, float sr)
    {
        hz = std::clamp (hz, 10.0f, sr * 0.45f);
        g = std::tan (pi * hz / sr);
        k = 1.0f / std::max (0.3f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0.0f; }

    // returns low-pass; band-pass in `band` if wanted
    float process (float x, float* band = nullptr)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        if (band) *band = v1;
        return v2;
    }
};

// Attack (linear), decay and release (exponential) envelope.
struct Envelope
{
    enum Stage { idle, attack, decay, sustain, release };
    Stage stage = idle;
    float level = 0.0f;
    float attackStep = 0.0f, decayCoef = 0.0f, releaseCoef = 0.0f, sustainLevel = 1.0f;

    void start (float sr, float attackS, float decayS, float sustain, float releaseS)
    {
        attackStep = 1.0f / std::max (1.0f, attackS * sr);
        decayCoef = std::exp (-6.9f / std::max (1.0f, decayS * sr));
        setRelease (sr, releaseS);
        sustainLevel = std::clamp (sustain, 0.0f, 1.0f);
        stage = attack;
    }
    void setRelease (float sr, float releaseS) { releaseCoef = std::exp (-6.9f / std::max (1.0f, releaseS * sr)); }
    void noteOff() { if (stage != idle) stage = release; }

    float next()
    {
        switch (stage)
        {
            case attack:
                level += attackStep;
                if (level >= 1.0f) { level = 1.0f; stage = decay; }
                break;
            case decay:
                level = sustainLevel + (level - sustainLevel) * decayCoef;
                if (level - sustainLevel < 1.0e-4f) { level = sustainLevel; stage = sustain; }
                if (level < 1.0e-4f) { level = 0.0f; stage = idle; }
                break;
            case sustain:
                if (sustainLevel <= 0.0f) stage = idle;
                break;
            case release:
                level *= releaseCoef;
                if (level < 1.0e-4f) { level = 0.0f; stage = idle; }
                break;
            case idle:
            default: break;
        }
        return level;
    }
};

// Cheap, deterministic white noise.
struct Noise
{
    uint32_t state = 0x12345678u;
    float next()
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (float) (int32_t) state * (1.0f / 2147483648.0f);
    }
};

// PolyBLEP correction for a band-limited saw.
inline float polyBlep (float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// Sine for a phase in [0, 1), accurate to about -70 dB; cheaper than std::sin.
inline float fastSin (float phase)
{
    float x = phase - std::floor (phase);
    x = x * 2.0f - 1.0f;                // -1..1  (= -pi..pi)
    const float y = 4.0f * x * (1.0f - std::abs (x));   // parabola
    return -(0.225f * (y * std::abs (y) - y) + y);
}

// Morphing oscillator: shape 0 = sine, 0.5 = triangle, 1 = saw.
inline float morphOsc (float phase, float dt, float shape)
{
    const float sine = fastSin (phase);
    // triangle and saw are phase-aligned with the sine, so morphing between
    // them does not thin the sound out by cancelling the fundamental
    float tp = phase + 0.25f;
    if (tp >= 1.0f) tp -= 1.0f;
    const float tri = 1.0f - 4.0f * std::abs (tp - 0.5f);
    if (shape <= 0.5f)
    {
        const float m = shape * 2.0f;
        return sine + (tri - sine) * m;
    }
    float saw = 1.0f - 2.0f * phase;
    saw += polyBlep (phase, dt);
    const float m = (shape - 0.5f) * 2.0f;
    return tri + (saw - tri) * m;
}
} // namespace sub
