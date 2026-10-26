#pragma once
// Shroud — multimode filter (12/24 dB) with resonance, drive and a one-knob DJ mode.

#include "../Module.h"

namespace ghost
{
class Shroud final : public Module
{
public:
    void prepare (double sampleRate, int) override { sr = sampleRate; reset(); }
    void reset() override
    {
        for (auto& ch : f) for (auto& s : ch) s.reset();
        mix.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        int type = p.getInt (SH_TYPE);
        const bool steep = p.getInt (SH_SLOPE) == 1;
        float cutoff = p.get (SH_CUTOFF);
        const float reso = p.get (SH_RESO);
        const float drive = p.get (SH_DRIVE);
        mix.setTarget (p.get (SH_MIX), n);

        if (type == 4) // DJ: left of centre = low-pass sweep, right = high-pass sweep
        {
            const float dj = p.get (SH_DJ);
            if (std::abs (dj) < 0.02f)
                type = -1; // dead zone: transparent
            else if (dj < 0) { type = 0; cutoff = 20000.0f * std::pow (2.0f, dj * 9.5f); }
            else             { type = 1; cutoff = 20.0f * std::pow (2.0f, dj * 9.5f); }
        }

        // Butterworth stage Qs, lifted by resonance on the last stage.
        const float qRes = 0.707f + reso * reso * 11.0f;
        const float q1 = steep ? 0.541f : qRes;
        const float q2 = steep ? 1.307f + reso * reso * 10.0f : qRes;
        for (int c = 0; c < 2; ++c) { f[c][0].set (cutoff, q1, sr); f[c][1].set (cutoff, q2, sr); }

        const float g = 1.0f + drive * 15.0f;
        const float makeup = 1.0f / std::sqrt (g);
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            const float m = mix.next();
            for (int c = 0; c < 2; ++c)
            {
                const float dry = ch[c][i];
                float x = drive > 0.001f ? dsp::fastTanh (dry * g) * makeup : dry;
                if (type >= 0)
                {
                    x = run (f[c][0], x, type);
                    if (steep) x = run (f[c][1], x, type);
                }
                ch[c][i] = dry + (x - dry) * m;
            }
        }
    }

private:
    static float run (dsp::Svf& s, float x, int type) noexcept
    {
        const auto o = s.tick (x);
        switch (type)
        {
            case 0:  return o.lp;
            case 1:  return o.hp;
            case 2:  return o.bp;
            default: return o.lp + o.hp; // notch
        }
    }

    double sr = 44100.0;
    dsp::Svf f[2][2];
    dsp::Ramp mix;
};
} // namespace ghost
