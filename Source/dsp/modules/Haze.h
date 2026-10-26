#pragma once
// Haze — chorus (2 voices in quadrature), ensemble (3 voices per side with a
// faster shimmer component) and vibrato (pitch wobble only).

#include "../Module.h"

namespace ghost
{
class Haze final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& d : line) d.allocate ((int) (sr * 0.07));
        reset();
    }
    void reset() override
    {
        for (auto& d : line) d.clear();
        phase = 0; fbL = fbR = 0;
        mix.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int mode = p.getInt (HZ_MODE);
        const float rate = p.get (HZ_RATE);
        const float depth = p.get (HZ_DEPTH);
        const float baseD = p.get (HZ_DELAY) * 0.001f * (float) sr;
        const float fb = p.get (HZ_FEEDBACK);
        const float width = p.get (HZ_WIDTH);
        mix.setTarget (p.get (HZ_MIX), n);
        const float inc = rate / (float) sr;
        const float swing = baseD * 0.9f * depth;
        const float rOffset = 0.25f * width; // quadrature at full width

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            line[0].push (dsp::sanitize (inL + fbL * fb));
            line[1].push (dsp::sanitize (inR + fbR * fb));
            phase += inc; if (phase >= 1) phase -= 1;

            float wl = 0, wr = 0;
            if (mode == 1) // ensemble
            {
                for (int v = 0; v < 3; ++v)
                {
                    const float ph = phase + (float) v / 3.0f;
                    const float fast = 0.15f * std::sin (dsp::kTwoPi * (ph * 6.3f));
                    wl += line[0].readLinear (baseD + swing * (std::sin (dsp::kTwoPi * ph) + fast));
                    wr += line[1].readLinear (baseD + swing * (std::sin (dsp::kTwoPi * (ph + rOffset)) + fast));
                }
                wl *= 0.4f; wr *= 0.4f;
            }
            else
            {
                wl = line[0].readCubic (baseD + swing * std::sin (dsp::kTwoPi * phase));
                wr = line[1].readCubic (baseD + swing * std::sin (dsp::kTwoPi * (phase + rOffset)));
            }
            fbL = wl; fbR = wr;

            if (mode != 2) // chorus / ensemble blend the voices with width control
            {
                const float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * width;
                wl = mid + side; wr = mid - side;
            }
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + wl * wg;
            R[i] = inR * dg + wr * wg;
        }
    }

private:
    double sr = 44100.0;
    dsp::DelayLine line[2];
    dsp::Ramp mix;
    float phase = 0, fbL = 0, fbR = 0;
};
} // namespace ghost
