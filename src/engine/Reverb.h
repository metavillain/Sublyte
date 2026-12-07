#pragma once

#include <vector>

namespace sub
{
// A long, soft hall: eight modulated delay lines mixed through a Hadamard
// matrix (a feedback delay network), with damping so the tail darkens as it
// fades. Returns only the wet signal.
class Reverb
{
public:
    void prepare (float sampleRate);
    void reset();
    void setSize (float size01);   // 0 = a room (~2 s), 1 = a cathedral (~12 s)
    void process (const float* inL, const float* inR, float* outL, float* outR, int n);

private:
    static constexpr int numLines = 8;
    static constexpr int lineSize = 32768;   // power of two
    static constexpr int numDiffusers = 4;

    struct Allpass
    {
        std::vector<float> buf;
        int pos = 0, len = 1;
        float process (float x)
        {
            const float d = buf[(size_t) pos];
            const float y = d - 0.6f * x;
            buf[(size_t) pos] = x + 0.6f * y;
            if (++pos >= len) pos = 0;
            return y;
        }
    };

    float sr = 48000.0f;
    std::vector<float> lines[numLines];
    float lengths[numLines] {};
    float gains[numLines] {};
    float damp[numLines] {};
    int writePos = 0;
    float dampCoef = 0.5f;
    float lfoPhase = 0.0f;
    std::vector<float> pre;
    int prePos = 0, preLen = 1;
    Allpass diffL[numDiffusers], diffR[numDiffusers];
    float hpL = 0.0f, hpR = 0.0f, hpCoef = 0.99f;
    float size = -1.0f;
};
} // namespace sub
