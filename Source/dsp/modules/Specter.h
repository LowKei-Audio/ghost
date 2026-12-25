#pragma once
// Specter (1.9) — a spectral delay: every band of the sound echoes at its own time.
//
// The sound (its mid) is split into 8, 12 or 16 bands by a tree of Linkwitz-Riley
// crossovers (log spaced, 90 Hz to 11 kHz), and each band has its own echo:
//   Time / Sync  the echo time at the middle band (Free: Time in ms; or a note);
//   Tilt         from -1 (the lows come back last) to +1 (the highs last): the band
//                times spread up to two octaves either side of Time, so a hit comes back
//                as a sweep, a chirp or a falling smear;
//   Scatter      moves each band's time by a random amount (from the Seed), up to 40%;
//   Feedback     each band repeats on its own time; Tone dulls the repeats;
//   Width        pans the bands alternately left and right.
// A filter bank, not an FFT, so there is no latency. Times glide when they change.

#include "../Module.h"

namespace ghost
{
class Specter final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& b : bands) b.line.allocate ((int) std::ceil (kMaxSeconds * sr) + 64);
        reset();
    }

    void reset() override
    {
        for (auto& b : bands) b.reset();
        for (auto& x : xover) x.reset();
        builtCount = -1;
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        static const int kCounts[] = { 8, 12, 16 };
        const int count = kCounts[std::clamp (p.getInt (SP_BANDS), 0, 2)];
        if (count != builtCount) build (count);
        if (ctx.discontinuity) for (auto& b : bands) { b.line.clear(); b.time = -1.0f; }

        const double beats = noteBeats (p.getInt (SP_SYNC));
        const float base = beats > 0.0 ? (float) (beats * 60.0 / std::max (20.0, ctx.bpm)) : p.get (SP_TIME) * 0.001f;
        const float tilt = p.get (SP_TILT), scatter = p.get (SP_SCATTER);
        const float fb = std::min (0.9f, p.get (SP_FEEDBACK));
        const float width = p.get (SP_WIDTH);
        mix.setTarget (p.get (SP_MIX), n);
        for (int b = 0; b < count; ++b)
        {
            auto& band = bands[(size_t) b];
            const float pos = (float) b / (float) (count - 1);                          // 0 lows .. 1 highs
            const float r = rng::unit (rng::hash64 (ctx.seed ^ 0x53504543u, (int64_t) b)) - 0.5f;
            const float secs = base * std::exp2 (tilt * 2.0f * (pos - 0.5f) * 2.0f) * (1.0f + scatter * r * 0.8f);
            const float target = std::clamp (secs, 0.005f, kMaxSeconds - 0.01f) * (float) sr;
            if (band.time < 0.0f) band.time = target;
            // Glide: a fifth of the way each chunk (about 3 ms at 48 kHz), ramped per sample.
            const float next = band.time + (target - band.time) * 0.2f;
            band.step = (next - band.time) / (float) std::max (1, n);
            band.tone.setHz (p.get (SP_TONE), sr);
            const float pan = width * 0.85f * ((b & 1) ? 1.0f : -1.0f);
            band.gl = std::sqrt (0.5f * (1.0f - pan));
            band.gr = std::sqrt (0.5f * (1.0f + pan));
        }

        float wl[kChunk] {}, wr[kChunk] {}, rest[kChunk];
        for (int i = 0; i < n; ++i) rest[i] = 0.5f * (L[i] + R[i]);
        // Band by band: peel the lowest band off the rest, echo it, carry on with the rest.
        for (int b = 0; b < count; ++b)
        {
            auto& band = bands[(size_t) b];
            for (int i = 0; i < n; ++i)
            {
                float x;
                if (b < count - 1)
                {
                    auto& xo = xover[(size_t) b];
                    const float v = rest[i];
                    x = xo.lp2.tick (xo.lp1.tick (v));
                    rest[i] = xo.hp2.tick (xo.hp1.tick (v));
                }
                else x = rest[i];
                band.time += band.step;
                const float echo = band.line.readLinear (band.time);
                band.line.push (dsp::sanitize (x + band.tone.lp (echo) * fb));
                wl[i] += echo * band.gl;
                wr[i] += echo * band.gr;
            }
        }
        for (auto& x : xover) x.flush();
        for (int i = 0; i < n; ++i)
        {
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + wl[i] * kOut * wg;
            R[i] = R[i] * dg + wr[i] * kOut * wg;
        }
    }

private:
    static constexpr int kMax = 16, kChunk = 32;
    static constexpr float kMaxSeconds = 2.5f;   // the longest band echo (a long Time with a full Tilt is held here)
    static constexpr float kOut = 2.4f;          // measured: mid only and panned bands, so +7.6 dB to sit level

    /** A second-order section, transposed direct form II. */
    struct Sos
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float tick (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() noexcept { z1 = z2 = 0; }
        void flush() noexcept { z1 = dsp::sanitize (z1); z2 = dsp::sanitize (z2); }
        void set (double hz, double sr, bool high) noexcept
        {
            const double w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w), alpha = std::sin (w) / (2.0 * 0.70710678118654752);
            const double a0 = 1.0 + alpha;
            const double k = high ? (1.0 + c) * 0.5 : (1.0 - c) * 0.5;
            b0 = (float) (k / a0); b1 = (float) ((high ? -2.0 : 2.0) * k / a0); b2 = b0;
            a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - alpha) / a0);
        }
    };
    struct Crossover   // Linkwitz-Riley 4th order: two Butterworth sections each way
    {
        Sos lp1, lp2, hp1, hp2;
        void reset() noexcept { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
        void flush() noexcept { lp1.flush(); lp2.flush(); hp1.flush(); hp2.flush(); }
    };
    struct Band
    {
        dsp::DelayLine line;
        dsp::OnePole tone;
        float time = -1.0f, step = 0.0f, gl = 0.7f, gr = 0.7f;
        void reset() noexcept { line.clear(); tone.reset(); time = -1.0f; step = 0.0f; }
    };

    void build (int count) noexcept
    {
        const double lo = 90.0, hi = 11000.0;
        for (int k = 0; k < count - 1; ++k)
        {
            const double hz = lo * std::pow (hi / lo, (double) k / (double) std::max (1, count - 2));
            auto& x = xover[(size_t) k];
            x.lp1.set (hz, sr, false); x.lp2.set (hz, sr, false);
            x.hp1.set (hz, sr, true);  x.hp2.set (hz, sr, true);
            x.reset();
        }
        for (auto& b : bands) b.reset();
        builtCount = count;
    }

    double sr = 44100.0;
    std::array<Band, kMax> bands;
    std::array<Crossover, kMax> xover;
    dsp::Ramp mix;
    int builtCount = -1;
};
} // namespace ghost
