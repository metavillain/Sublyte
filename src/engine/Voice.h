#pragma once

#include "Dsp.h"
#include "SampleSet.h"
#include "Sounds.h"

#include <vector>

namespace sub
{
// One playing note: the recording and the synth side by side, blended, through
// one envelope. Reads its layer's SoundSettings live, so knob moves are heard
// on held notes.
class Voice
{
public:
    void prepare (float sampleRate);
    void start (int note, float velocity, const SoundSettings* settings, const SampleSet* samples, uint32_t seed);
    void release();
    bool isActive() const { return active; }
    bool isReleasing() const { return active && env.stage == Envelope::release; }
    float level() const { return env.level; }

    // Adds n samples into L and R.
    void render (float* L, float* R, int n);

    int note = -1;
    uint64_t order = 0;   // start order, for voice stealing

private:
    void renderPad (float& l, float& r, float pitchRatio);
    float renderPluck (float pitchRatio);
    float renderSympathetic (float in);
    float renderBell (float pitchRatio);

    float sr = 48000.0f;
    bool active = false;
    const SoundSettings* settings = nullptr;
    Envelope env;
    float velocityGain = 1.0f;
    float baseHz = 440.0f;
    float pan = 0.0f;
    float ageSeconds = 0.0f;

    // recording
    const SampleZone* zone = nullptr;
    double samplePos = 0.0, sampleStep = 1.0;
    bool sampleDone = true;
    Svf sampleFilterL, sampleFilterR;

    // synth: pad
    static constexpr int maxUnison = 7;
    float phases[maxUnison] {};
    float detuneRatio[maxUnison] {};
    float unisonPan[maxUnison] {};
    Svf padFilterL, padFilterR, airFilter;
    Noise noise;

    // synth: pluck
    std::vector<float> ks;
    int ksWrite = 0;
    float ksPeriod = 100.0f, ksPrev = 0.0f, ksLoopGain = 0.99f, ksDamp = 0.3f, dcX = 0.0f, dcY = 0.0f;
    Svf bodyLow, bodyHigh;

    // synth: the sitar's sympathetic strings, tuned above the played note and
    // set ringing by it
    static constexpr int numSympathetic = 3;
    static constexpr int sympSize = 2048;   // power of two
    std::vector<float> symp;                // numSympathetic delay lines of sympSize
    float sympPeriod[numSympathetic] {}, sympPrev[numSympathetic] {}, sympGain = 0.99f;
    int sympWrite = 0;

    // synth: bell
    float bellCarrier = 0.0f, bellMod = 0.0f, bellIndex = 0.0f, bellIndexDecay = 0.9999f;

    // movement
    float vibPhase = 0.0f, driftPhase = 0.0f, driftRate = 0.1f;
    int controlCounter = 0;
};
} // namespace sub
