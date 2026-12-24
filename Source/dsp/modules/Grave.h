#pragma once
// Grave (1.4) — a musical 3-band EQ: low shelf, a bell with a width, a high shelf.
//
// Each band is a Simper (trapezoidal) state-variable filter with mixed outputs, so
// the frequency and gain can be modulated (Ritual sweeping the bell) without the
// zipper or blow-ups of a biquad whose coefficients jump. Every band at 0 dB is an
// exact pass-through. Frequencies and gains are smoothed per 32-sample chunk
// (15 ms), and the coefficients follow.

#include "../Module.h"
#include <complex>

namespace ghost
{
class Grave final : public Module
{
public:
    /** One band: an SVF whose low/band/through outputs are mixed into a shelf or a bell. */
    struct Band
    {
        enum Shape { LowShelf, Bell, HighShelf };
        float a1 = 0, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;
        float ic1[2] {}, ic2[2] {};

        void set (Shape shape, float hz, float db, float q, double sr) noexcept
        {
            hz = std::clamp (hz, 10.0f, (float) sr * 0.45f);
            const float A = std::pow (10.0f, db / 40.0f);
            float g = std::tan (dsp::kPi * hz / (float) sr), k = 1.0f / std::max (q, 0.05f);
            switch (shape)
            {
                case LowShelf:  g /= std::sqrt (A); m0 = 1; m1 = k * (A - 1); m2 = A * A - 1; break;
                case HighShelf: g *= std::sqrt (A); m0 = A * A; m1 = k * (1 - A) * A; m2 = 1 - A * A; break;
                case Bell:      k = 1.0f / (std::max (q, 0.05f) * A); m0 = 1; m1 = k * (A * A - 1); m2 = 0; break;
            }
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }
        void reset() noexcept { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; }
        float tick (float v0, int c) noexcept
        {
            const float v3 = v0 - ic2[c];
            const float v1 = a1 * ic1[c] + a2 * v3;
            const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
            ic1[c] = dsp::sanitize (2.0f * v1 - ic1[c]);
            ic2[c] = dsp::sanitize (2.0f * v2 - ic2[c]);
            return m0 * v0 + m1 * v1 + m2 * v2;
        }
    };

    void prepare (double sampleRate, int maxChunk) override
    {
        sr = sampleRate;
        smooth = (float) std::exp (-(double) maxChunk / (0.015 * sr));
        reset();
    }
    void reset() override
    {
        for (auto& b : bands) b.reset();
        primed = false;
        mix.primed = out.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        // Targets: frequencies in log2 (an even sweep), gains in dB.
        const float t[7] = { std::log2 (p.get (GV_LOW_FREQ)), p.get (GV_LOW_GAIN),
                             std::log2 (p.get (GV_MID_FREQ)), p.get (GV_MID_GAIN), p.get (GV_MID_Q),
                             std::log2 (p.get (GV_HIGH_FREQ)), p.get (GV_HIGH_GAIN) };
        bool moved = ! primed;
        for (int k = 0; k < 7; ++k)
        {
            const float v = primed ? t[k] + (cur[k] - t[k]) * smooth : t[k];
            moved |= std::abs (v - cur[k]) > 1.0e-6f;
            cur[k] = std::abs (v - t[k]) < 1.0e-5f ? t[k] : v;
        }
        primed = true;
        if (moved)
        {
            bands[0].set (Band::LowShelf,  std::exp2 (cur[0]), cur[1], 0.7071f, sr);
            bands[1].set (Band::Bell,      std::exp2 (cur[2]), cur[3], cur[4], sr);
            bands[2].set (Band::HighShelf, std::exp2 (cur[5]), cur[6], 0.7071f, sr);
        }
        out.setTarget (dsp::dbToGain (p.get (GV_OUT)), n);
        mix.setTarget (p.get (GV_MIX), n);
        for (int i = 0; i < n; ++i)
        {
            float yl = L[i], yr = R[i];
            for (auto& b : bands) { yl = b.tick (yl, 0); yr = b.tick (yr, 1); }
            const float g = out.next(), m = mix.next();
            L[i] += (yl * g - L[i]) * m;
            R[i] += (yr * g - R[i]) * m;
        }
    }

    /** Tests: the magnitude (dB) at `hz` of the bands as currently set. */
    float responseDb (float hz) const noexcept
    {
        // Evaluate each band's transfer function at z = e^jw (exact for the trapezoidal SVF).
        const double w = 2.0 * 3.141592653589793 * hz / sr;
        std::complex<double> h (1.0, 0.0);
        const std::complex<double> z = std::polar (1.0, w), zi = 1.0 / z;
        for (const auto& b : bands)
        {
            // Bilinear: s = (1 - z^-1) / (1 + z^-1) scaled by g; g recovered from a2/a1.
            const double g = (double) b.a2 / (double) b.a1;
            const double k = (1.0 / (double) b.a1 - 1.0 - g * g) / g;
            const std::complex<double> s = (1.0 - zi) / (1.0 + zi) / g;   // normalised Laplace variable
            const std::complex<double> den = s * s + k * s + 1.0;
            const std::complex<double> lp = 1.0 / den, bp = s / den;
            h *= (double) b.m0 + (double) b.m1 * bp + (double) b.m2 * lp;
        }
        return (float) (20.0 * std::log10 (std::abs (h) + 1.0e-20));
    }

private:
    double sr = 44100.0;
    float smooth = 0.95f;
    float cur[7] {};
    bool primed = false;
    Band bands[3];
    dsp::Ramp mix, out;
};
} // namespace ghost
