#pragma once
// Crypt — 8-line feedback delay network reverb (Hadamard mixing) with input
// diffusion, pre-delay, damping, low cut, gentle line modulation and width.
// Types change the line lengths and diffusion: Room, Plate, Hall, Chamber.

#include "../Module.h"

namespace ghost
{
class Crypt final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        const int maxLine = (int) (sr * 0.16); // longest base line * max scales, with headroom
        for (auto& l : lines) l.allocate (maxLine);
        for (auto& ch : diff) for (auto& a : ch) a.allocate ((int) (sr * 0.03));
        pre.allocate ((int) (sr * 0.26));
        reset();
    }
    void reset() override
    {
        for (auto& l : lines) l.clear();
        for (auto& ch : diff) for (auto& a : ch) a.clear();
        for (auto& d : damp) d.reset();
        for (auto& h : lowCut) h.reset();
        pre.clear();
        scaleSmoothed = -1;
        modPhase = 0;
        mix.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int type = p.getInt (CR_TYPE);
        static const float typeScale[] = { 0.42f, 0.68f, 1.0f, 0.8f };
        static const float typeDiffusion[] = { 0.62f, 0.75f, 0.65f, 0.7f };
        static const float typeBright[] = { 1.0f, 1.35f, 0.9f, 1.05f };
        const float targetScale = typeScale[std::clamp (type, 0, 3)] * (0.55f + p.get (CR_SIZE) * 1.05f);
        if (scaleSmoothed < 0) scaleSmoothed = targetScale;
        scaleSmoothed += (targetScale - scaleSmoothed) * 0.05f; // per chunk glide

        static const float baseMs[kLines] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.4f, 73.1f };
        const float t60 = p.get (CR_DECAY);
        const float modMs = p.get (CR_MOD) * 0.8f;
        float len[kLines], gain[kLines];
        for (int l = 0; l < kLines; ++l)
        {
            len[l] = baseMs[l] * 0.001f * scaleSmoothed * (float) sr;
            gain[l] = std::pow (10.0f, -3.0f * len[l] / (t60 * (float) sr));
        }
        const float dampHz = (1500.0f + 17000.0f * (1.0f - p.get (CR_DAMP)) * (1.0f - p.get (CR_DAMP))) * typeBright[std::clamp (type, 0, 3)];
        for (auto& d : damp) d.setHz (dampHz, sr);
        lowCut[0].setHz (p.get (CR_LOWCUT), sr); lowCut[1].setHz (p.get (CR_LOWCUT), sr);
        const float g = typeDiffusion[std::clamp (type, 0, 3)];
        static const float diffMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        for (int c = 0; c < 2; ++c)
            for (int a = 0; a < 4; ++a)
            {
                diff[c][a].g = g;
                diff[c][a].len = std::max (1, (int) (diffMs[a] * (c ? 1.07f : 1.0f) * 0.001f * (float) sr * std::min (1.0f, scaleSmoothed)));
            }
        const float preSamples = std::max (1.0f, p.get (CR_PREDELAY) * 0.001f * (float) sr);
        const float width = p.get (CR_WIDTH);
        mix.setTarget (p.get (CR_MIX), n);
        const float modInc = 0.43f / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            pre.push ((inL + inR) * 0.5f);
            // Keep the stereo image going in: L feeds even lines, R odd lines.
            const float preOut = pre.readLinear (preSamples);
            float xl = lowCut[0].hp (preOut + (inL - inR) * 0.25f);
            float xr = lowCut[1].hp (preOut - (inL - inR) * 0.25f);
            for (int a = 0; a < 4; ++a) { xl = diff[0][a].tick (xl); xr = diff[1][a].tick (xr); }

            modPhase += modInc; if (modPhase >= 1) modPhase -= 1;
            const float mod = modMs * 0.001f * (float) sr;
            float y[kLines];
            for (int l = 0; l < kLines; ++l)
            {
                float d = len[l];
                if (l == 0) d += mod * std::sin (dsp::kTwoPi * modPhase);
                if (l == 5) d += mod * std::sin (dsp::kTwoPi * (modPhase * 1.37f + 0.3f));
                y[l] = damp[l].lp (lines[l].readLinear (d));
            }

            // 8-point fast Hadamard transform, normalised.
            float h[kLines];
            for (int l = 0; l < kLines; ++l) h[l] = y[l];
            for (int s = 1; s < kLines; s <<= 1)
                for (int b = 0; b < kLines; b += s << 1)
                    for (int k = b; k < b + s; ++k)
                    {
                        const float u = h[k], v = h[k + s];
                        h[k] = u + v; h[k + s] = u - v;
                    }
            for (int l = 0; l < kLines; ++l)
                lines[l].push (dsp::sanitize (h[l] * 0.35355339f * gain[l] + ((l & 1) ? xr : xl)));

            // Output taps, scaled for roughly unity loudness (measured).
            float wl = (y[0] - y[1] + y[2] - y[3] + y[4] - y[5] + y[6] - y[7]) * 0.185f;
            float wr = (y[0] + y[1] - y[2] - y[3] + y[4] + y[5] - y[6] - y[7]) * 0.185f;
            const float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * width;
            wl = mid + side; wr = mid - side;

            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + wl * wg;
            R[i] = inR * dg + wr * wg;
        }
    }

private:
    static constexpr int kLines = 8;
    double sr = 44100.0;
    dsp::DelayLine lines[kLines], pre;
    dsp::Allpass diff[2][4];
    dsp::OnePole damp[kLines], lowCut[2];
    dsp::Ramp mix;
    float scaleSmoothed = -1, modPhase = 0;
};
} // namespace ghost
