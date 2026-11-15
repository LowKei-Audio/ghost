#pragma once
// Small, allocation-free DSP building blocks shared by all modules.

#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdint>

namespace ghost::dsp
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float clamp01 (float v) noexcept   { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

/** Maps a linear level to 0..1 across -60..0 dB (used for mod sources and meters). */
inline float levelTo01 (float lin) noexcept { return clamp01 ((gainToDb (lin) + 60.0f) / 60.0f); }

/** Coefficient for a one-pole smoother with the given time constant. */
inline float timeCoef (float seconds, double sr) noexcept
{
    return seconds <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (seconds * sr));
}

/** Cheap tanh for saturation stages (|error| < 0.3% in range). */
inline float fastTanh (float x) noexcept
{
    if (x > 4.0f) return 1.0f;
    if (x < -4.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/** Flushes denormals / non-finite values to zero. Used on feedback paths so a
    bad state can never latch and leave a slot silent or screaming. */
inline float sanitize (float v) noexcept
{
    return (std::isfinite (v) && std::abs (v) > 1.0e-15f) ? v : 0.0f;
}

// ---------------------------------------------------------------------------
/** Topology-preserving state-variable filter (Simper). One instance per channel. */
struct Svf
{
    float ic1 = 0, ic2 = 0;
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;

    void set (float cutoffHz, float q, double sr) noexcept
    {
        cutoffHz = std::clamp (cutoffHz, 10.0f, (float) sr * 0.49f);
        g = std::tan (kPi * cutoffHz / (float) sr);
        k = 1.0f / std::max (q, 0.05f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0; }

    struct Out { float lp, bp, hp; };
    Out tick (float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = sanitize (2.0f * v1 - ic1);
        ic2 = sanitize (2.0f * v2 - ic2);
        return { v2, v1, v0 - k * v1 - v2 };
    }
    float lp (float x) noexcept { return tick (x).lp; }
    float hp (float x) noexcept { return tick (x).hp; }
    float bp (float x) noexcept { return tick (x).bp; }
};

/** One-pole low-pass. */
struct OnePole
{
    float z = 0, a = 0;
    void setHz (float hz, double sr) noexcept { a = (float) std::exp (-kTwoPi * std::clamp (hz, 1.0f, (float) sr * 0.49f) / sr); }
    void reset() noexcept { z = 0; }
    float lp (float x) noexcept { z = sanitize (x + (z - x) * a); return z; }
    float hp (float x) noexcept { return x - lp (x); }
};

/** Peak envelope follower with separate attack / release. */
struct Envelope
{
    float env = 0, att = 0, rel = 0;
    void set (float attackS, float releaseS, double sr) noexcept { att = timeCoef (attackS, sr); rel = timeCoef (releaseS, sr); }
    void reset() noexcept { env = 0; }
    float tick (float x) noexcept
    {
        x = std::abs (x);
        env = sanitize (x > env ? x + (env - x) * att : x + (env - x) * rel);
        return env;
    }
};

/** Circular delay line with linear and cubic (Hermite) fractional reads. */
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void allocate (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        w = 0;
    }
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    int capacity() const noexcept { return mask - 3; }

    void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }

    /** Sample written `d` samples ago (d >= 1 is the most recent completed write). */
    float at (int d) const noexcept { return buf[(size_t) ((w - d) & mask)]; }

    float readLinear (float d) const noexcept
    {
        d = std::clamp (d, 1.0f, (float) capacity());
        const int i = (int) d;
        const float f = d - (float) i;
        return at (i) + (at (i + 1) - at (i)) * f;
    }
    float readCubic (float d) const noexcept
    {
        d = std::clamp (d, 2.0f, (float) capacity() - 2.0f);
        const int i = (int) d;
        const float f = d - (float) i;
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

/** Schroeder all-pass diffuser (used by the reverb). */
struct Allpass
{
    DelayLine d;
    int len = 1;
    float g = 0.6f;
    void allocate (int maxLen) { d.allocate (maxLen); }
    void clear() noexcept { d.clear(); }
    float tick (float x) noexcept
    {
        const float delayed = d.at (len);
        const float v = x + g * delayed;
        d.push (sanitize (v));
        return delayed - g * v;
    }
    /** As tick(), at a fractional length that may move every sample (a glide). */
    float tickFrac (float x, float lenF) noexcept
    {
        const float delayed = d.readLinear (lenF);
        const float v = x + g * delayed;
        d.push (sanitize (v));
        return delayed - g * v;
    }
};

/** RBJ biquad (used for shelving / peaking tone stages). Transposed DF2. */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() noexcept { z1 = z2 = 0; }
    float tick (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = sanitize (b1 * x - a1 * y + z2);
        z2 = sanitize (b2 * x - a2 * y);
        return y;
    }
    void setNormalised (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    void lowShelf (float hz, float db, double sr) noexcept
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w);
        const double s = std::sin (w), alpha = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * alpha;
        setNormalised (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                       (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void highShelf (float hz, float db, double sr) noexcept
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w);
        const double s = std::sin (w), alpha = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * alpha;
        setNormalised (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                       (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
    void peak (float hz, float q, float db, double sr) noexcept
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * 3.14159265358979323846 * hz / sr;
        const double alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
        setNormalised (1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
    }
};

/** Linear per-sample ramp from the previous chunk value to the new one.
    Keeps gain and mix changes click-free. */
struct Ramp
{
    float current = 0, target = 0, step = 0;
    bool primed = false;
    void setTarget (float t, int n) noexcept
    {
        if (! primed) { current = target = t; step = 0; primed = true; return; }
        target = t;
        step = n > 0 ? (target - current) / (float) n : 0.0f;
    }
    float next() noexcept { current += step; return current; }
    void snap (float v) noexcept { current = target = v; step = 0; primed = true; }
};

/** Eases a cyclic position (in cycles) across a playhead jump: arm() at the
    jump, then the position continues from where it was and glides onto the new
    one, the shortest way round, over ~15 ms. A snap moves an LFO, a pump or a
    gate pattern to a new place in one sample, which is heard as a click. */
struct CycleGlide
{
    void prepare (double sampleRate) noexcept { k = std::exp (-1.0 / (0.015 * sampleRate)); reset(); }
    void reset() noexcept { offset = last = 0; armed = gliding = primed = false; }
    void arm() noexcept { armed = primed; }
    double next (double cycles) noexcept
    {
        if (armed)
        {
            double d = last - cycles;
            d -= std::round (d);
            offset = d;
            gliding = std::abs (d) > 1.0e-7;
            armed = false;
        }
        double out = cycles;
        if (gliding)
        {
            out += offset;
            offset *= k;
            if (std::abs (offset) < 1.0e-7) { offset = 0; gliding = false; }
        }
        last = out;
        primed = true;
        return out;
    }
    double k = 0.9986, offset = 0, last = 0;
    bool armed = false, gliding = false, primed = false;
};

/** Equal-power dry/wet gains. Used where the wet signal is decorrelated from
    the dry (delays, reverbs, grains, spectral) so 50% mix does not dip in level. */
inline void equalPowerMix (float m, float& dry, float& wet) noexcept
{
    dry = std::cos (m * kPi * 0.5f);
    wet = std::sin (m * kPi * 0.5f);
}

/** Equal-power pan gains for p in [-1, 1]. */
inline void panGains (float p, float& l, float& r) noexcept
{
    const float a = (std::clamp (p, -1.0f, 1.0f) + 1.0f) * (kPi * 0.25f);
    l = std::cos (a) * 1.41421356f;
    r = std::sin (a) * 1.41421356f;
}
} // namespace ghost::dsp
