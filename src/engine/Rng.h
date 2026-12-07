#pragma once

#include <cstdint>

namespace sub
{
// Sublyte's own random numbers.
//
// The C++ library's distributions (std::uniform_int_distribution and friends)
// are allowed to give different numbers on MSVC and Clang, so the same roll
// would give a different chord loop on Windows and on Mac, and a saved song
// would re-open with other chords. Everything here is integer arithmetic with
// a fixed algorithm (SplitMix64), so it is the same on every machine.
// CLAUDE.md invariant 2; the --test determinism golden checks it.
class Rng
{
public:
    explicit Rng (uint64_t seed) : state (seed) {}

    uint32_t next()
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return (uint32_t) ((z ^ (z >> 31)) >> 32);
    }

    // 0 .. n-1
    int below (int n) { return n <= 1 ? 0 : (int) (((uint64_t) next() * (uint32_t) n) >> 32); }

    // Integer percent chance, so no floating point decides a roll.
    bool percent (int p) { return below (100) < p; }

    // [0, 1) for sound only (velocities, tiny timing), never for choices that
    // decide which notes play.
    float unit() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }

    // Index picked with integer weights; -1 if every weight is 0.
    int pickWeighted (const int* weights, int n)
    {
        int total = 0;
        for (int i = 0; i < n; ++i) total += weights[i] > 0 ? weights[i] : 0;
        if (total <= 0) return -1;
        int r = below (total);
        for (int i = 0; i < n; ++i)
        {
            const int w = weights[i] > 0 ? weights[i] : 0;
            if (r < w) return i;
            r -= w;
        }
        return n - 1;
    }

private:
    uint64_t state;
};

// Combines numbers into a new seed (e.g. the loop's seed and a pass number).
inline uint64_t mixSeed (uint64_t a, uint64_t b, uint64_t c = 0)
{
    Rng r (a * 0x9E3779B97F4A7C15ull ^ (b + 0x632BE59BD9B4E019ull) * 0xC2B2AE3D27D4EB4Full ^ (c << 17));
    return ((uint64_t) r.next() << 32) | r.next();
}
} // namespace sub
