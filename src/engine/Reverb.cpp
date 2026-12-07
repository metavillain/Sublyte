#include "Reverb.h"

#include "Dsp.h"

#include <cmath>

namespace sub
{
namespace
{
const float lineMs[8] = { 43.1f, 51.7f, 61.3f, 69.9f, 78.5f, 89.3f, 97.7f, 109.1f };
const float diffuserMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
constexpr float preDelayMs = 25.0f;
constexpr int mask = 32768 - 1;

void hadamard8 (float* x)
{
    for (int h = 1; h < 8; h *= 2)
        for (int i = 0; i < 8; i += h * 2)
            for (int j = i; j < i + h; ++j)
            {
                const float a = x[j], b = x[j + h];
                x[j] = a + b;
                x[j + h] = a - b;
            }
    for (int i = 0; i < 8; ++i) x[i] *= 0.35355339f;   // 1 / sqrt(8)
}
} // namespace

void Reverb::prepare (float sampleRate)
{
    sr = sampleRate;
    for (auto& l : lines) l.assign ((size_t) lineSize, 0.0f);
    preLen = std::max (1, (int) (preDelayMs * 0.001f * sr));
    pre.assign ((size_t) preLen, 0.0f);
    for (int i = 0; i < numDiffusers; ++i)
    {
        diffL[i].len = std::max (1, (int) (diffuserMs[i] * 0.001f * sr));
        diffR[i].len = std::max (1, (int) (diffuserMs[i] * 1.13f * 0.001f * sr));
        diffL[i].buf.assign ((size_t) diffL[i].len, 0.0f);
        diffR[i].buf.assign ((size_t) diffR[i].len, 0.0f);
    }
    dampCoef = 1.0f - std::exp (-twoPi * 5500.0f / sr);
    hpCoef = std::exp (-twoPi * 90.0f / sr);
    size = -1.0f;
    setSize (0.7f);
    reset();
}

void Reverb::reset()
{
    for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
    std::fill (pre.begin(), pre.end(), 0.0f);
    for (int i = 0; i < numDiffusers; ++i)
    {
        std::fill (diffL[i].buf.begin(), diffL[i].buf.end(), 0.0f);
        std::fill (diffR[i].buf.begin(), diffR[i].buf.end(), 0.0f);
        diffL[i].pos = diffR[i].pos = 0;
    }
    for (auto& d : damp) d = 0.0f;
    writePos = prePos = 0;
    hpL = hpR = 0.0f;
    lfoPhase = 0.0f;
}

void Reverb::setSize (float s)
{
    s = std::clamp (s, 0.0f, 1.0f);
    if (s == size) return;
    size = s;
    const float scale = 0.6f + 0.8f * s;
    const float t60 = 1.8f + 10.0f * s;
    for (int i = 0; i < numLines; ++i)
    {
        lengths[i] = lineMs[i] * 0.001f * sr * scale;
        gains[i] = std::pow (10.0f, -3.0f * lengths[i] / (t60 * sr));
    }
}

void Reverb::process (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    const float modDepth = 6.0f * sr / 48000.0f;
    for (int s = 0; s < n; ++s)
    {
        // pre-delay, then smear the input with allpasses so the tail starts soft
        float xl = pre[(size_t) prePos];
        pre[(size_t) prePos] = 0.5f * (inL[s] + inR[s]);
        if (++prePos >= preLen) prePos = 0;
        float xr = xl + 0.3f * (inL[s] - inR[s]);
        for (int i = 0; i < numDiffusers; ++i) { xl = diffL[i].process (xl); xr = diffR[i].process (xr); }

        lfoPhase += 0.3f / sr;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;

        float y[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            float d = lengths[i];
            if (i < 4) d += modDepth * fastSin (lfoPhase + 0.25f * (float) i);
            const float rp = (float) writePos - d;
            const int i0 = (int) std::floor (rp);
            const float f = rp - (float) i0;
            const auto& line = lines[i];
            y[i] = line[(size_t) (i0 & mask)] * (1.0f - f) + line[(size_t) ((i0 + 1) & mask)] * f;
        }

        float l = (y[0] + y[1] - y[2] - y[3] + y[4] + y[5] - y[6] - y[7]) * 0.35f;
        float r = (y[0] - y[1] + y[2] - y[3] + y[4] - y[5] + y[6] - y[7]) * 0.35f;

        float v[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            damp[i] += (y[i] - damp[i]) * dampCoef;
            v[i] = damp[i] * gains[i];
        }
        hadamard8 (v);
        for (int i = 0; i < numLines; ++i)
            lines[i][(size_t) (writePos & mask)] = v[i] + ((i & 1) ? xr : xl) * 0.5f;
        writePos = (writePos + 1) & mask;

        // keep the low end of the tail clean
        hpL = hpCoef * hpL + (1.0f - hpCoef) * l;
        hpR = hpCoef * hpR + (1.0f - hpCoef) * r;
        outL[s] = l - hpL;
        outR[s] = r - hpR;
    }
}
} // namespace sub
