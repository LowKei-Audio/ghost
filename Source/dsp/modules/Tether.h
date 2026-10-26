#pragma once
// Tether — stereo utility: width (0-200%), mid/side gain, mono-below-frequency
// (Linkwitz-Riley high-pass on the side signal) and balance.

#include "../Module.h"

namespace ghost
{
class Tether final : public Module
{
public:
    void prepare (double sampleRate, int) override { sr = sampleRate; reset(); }
    void reset() override
    {
        sideHp[0].reset(); sideHp[1].reset();
        mix.primed = width.primed = mid.primed = side.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        width.setTarget (p.get (TE_WIDTH), n);
        mid.setTarget (dsp::dbToGain (p.get (TE_MID)), n);
        side.setTarget (dsp::dbToGain (p.get (TE_SIDE)), n);
        mix.setTarget (p.get (TE_MIX), n);
        const float monoHz = p.get (TE_MONO);
        const bool monoBass = monoHz >= 20.0f;
        if (monoBass) { sideHp[0].set (monoHz, 0.7071f, sr); sideHp[1].set (monoHz, 0.7071f, sr); }
        const float bal = p.get (TE_BALANCE);
        const float gl = bal > 0 ? 1.0f - bal : 1.0f;
        const float gr = bal < 0 ? 1.0f + bal : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            const float m = (inL + inR) * 0.5f * mid.next();
            float s = (inL - inR) * 0.5f;
            if (monoBass) s = sideHp[1].hp (sideHp[0].hp (s)); // LR4 = two Butterworth stages
            s *= width.next() * side.next();
            const float k = mix.next();
            L[i] = inL + ((m + s) * gl - inL) * k;
            R[i] = inR + ((m - s) * gr - inR) * k;
        }
    }

private:
    double sr = 44100.0;
    dsp::Svf sideHp[2];
    dsp::Ramp mix, width, mid, side;
};
} // namespace ghost
