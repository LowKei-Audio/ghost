#pragma once
// Deterministic randomness.
//
// Ghost never uses a free-running random generator on the audio path. Every
// random decision is a hash of (seed, absolute timeline position), so the
// same project renders identically in real time and in an offline bounce,
// regardless of the host's block size.

#include <cstdint>
#include <cmath>

namespace ghost::rng
{
inline uint32_t hash32 (uint32_t x) noexcept
{
    // lowbias32 (Chris Wellons)
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

inline uint32_t hash (uint32_t a, uint32_t b) noexcept
{
    return hash32 (a ^ hash32 (b + 0x9e3779b9U));
}

inline uint32_t hash64 (uint32_t seed, int64_t v) noexcept
{
    const auto u = (uint64_t) v;
    return hash (hash (seed, (uint32_t) (u & 0xffffffffU)), (uint32_t) (u >> 32));
}

/** Uniform float in [0, 1). */
inline float unit (uint32_t h) noexcept { return (float) (h >> 8) * (1.0f / 16777216.0f); }

/** Small xorshift generator for several draws from one deterministic seed. */
struct Rand
{
    uint32_t s;
    explicit Rand (uint32_t seedHash) noexcept : s (seedHash ? seedHash : 0x1234567U) {}
    uint32_t next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float next01() noexcept { return unit (next()); }
    float nextBi() noexcept { return next01() * 2.0f - 1.0f; }
};

/** Smooth 1-D value noise in [0, 1], Catmull-Rom interpolated.
    Gives the wandering (Brownian-feeling) motion of the Wanderer LFOs as a
    pure function of time, so it is reproducible at any timeline position. */
inline float valueNoise (uint32_t seed, double t) noexcept
{
    const double fl = std::floor (t);
    const auto i = (int64_t) fl;
    const auto f = (float) (t - fl);
    const float p0 = unit (hash64 (seed, i - 1));
    const float p1 = unit (hash64 (seed, i));
    const float p2 = unit (hash64 (seed, i + 1));
    const float p3 = unit (hash64 (seed, i + 2));
    const float a = -0.5f * p0 + 1.5f * p1 - 1.5f * p2 + 0.5f * p3;
    const float b = p0 - 2.5f * p1 + 2.0f * p2 - 0.5f * p3;
    const float c = -0.5f * p0 + 0.5f * p2;
    const float v = ((a * f + b) * f + c) * f + p1;
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
} // namespace ghost::rng
