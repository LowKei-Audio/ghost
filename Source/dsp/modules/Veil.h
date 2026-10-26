#pragma once
// Veil — distance and occlusion. Places the sound in the next room, behind a
// wall, underwater or inside an old radio.

#include "../Module.h"

namespace ghost
{
class Veil final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& d : early) d.allocate ((int) (sr * 0.03));
        for (auto& d : wob) d.allocate ((int) (sr * 0.02));
        reset();
    }
    void reset() override
    {
        for (auto& ch : f) for (auto& s : ch) s.reset();
        for (auto& b : thump) b.reset();
        for (auto& d : early) d.clear();
        for (auto& d : wob) d.clear();
        wobPhase = 0;
        mix.primed = gain.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int mode = p.getInt (VE_MODE);
        const float dist = p.get (VE_DISTANCE);
        const float occ = p.get (VE_OCCLUDE);
        const float wobble = p.get (VE_WOBBLE);
        mix.setTarget (p.get (VE_MIX), n);

        float cutoff = 20000, q = 0.707f, hpHz = 20, levelDb = 0, reflect = 0, narrow = 0, drive = 0;
        float wobDepthMs = 0, wobRate = 0.4f, cutWob = 0;
        switch (mode)
        {
            case 0: // next room
                cutoff = dsp::lerp (12000.0f, 1100.0f, dist) * (1.0f - occ * 0.5f);
                levelDb = -dist * 9.0f; reflect = 0.25f + dist * 0.3f; narrow = dist * 0.6f;
                wobDepthMs = wobble * 0.6f;
                break;
            case 1: // behind a wall
                cutoff = dsp::lerp (3000.0f, 280.0f, dist) * (1.0f - occ * 0.6f);
                q = 0.9f; levelDb = -3.0f - dist * 9.0f; narrow = 0.85f; reflect = 0.1f;
                wobDepthMs = wobble * 0.4f;
                break;
            case 2: // underwater
                cutoff = dsp::lerp (2600.0f, 380.0f, dist) * (1.0f - occ * 0.4f);
                q = 1.4f + occ * 2.5f; levelDb = -dist * 6.0f; narrow = 0.4f;
                wobDepthMs = 1.5f + wobble * 4.0f; wobRate = 0.25f + wobble * 0.6f; cutWob = 0.35f;
                break;
            default: // old radio
                hpHz = dsp::lerp (280.0f, 700.0f, dist);
                cutoff = dsp::lerp (3800.0f, 1800.0f, dist) * (1.0f - occ * 0.3f);
                q = 1.1f; levelDb = -2.0f - dist * 4.0f; narrow = 1.0f; drive = 1.0f + occ * 6.0f;
                wobDepthMs = wobble * 1.2f; wobRate = 0.9f;
                break;
        }
        gain.setTarget (dsp::dbToGain (levelDb), n);
        // The thump of low end through a wall.
        for (auto& b : thump) b.peak (110.0f, 1.0f, mode == 1 ? 4.0f + occ * 4.0f : 0.0f, sr);

        const float wobInc = wobRate / (float) sr;
        const float wobAmp = wobDepthMs * 0.001f * (float) sr;
        const float wobBase = wobAmp + 2.0f;
        const float earlyD = 0.011f * (float) sr;

        // Cutoff wobble (underwater) is applied per chunk to keep the filter cheap.
        const float wobNow = std::sin (dsp::kTwoPi * wobPhase);
        const float cut = cutoff * (1.0f + cutWob * wobNow);
        for (int c = 0; c < 2; ++c)
        {
            f[c][0].set (cut, q, sr);
            f[c][1].set (cut, 0.707f, sr);
            f[c][2].set (hpHz, 0.707f, sr);
        }

        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            wobPhase += wobInc; if (wobPhase >= 1) wobPhase -= 1;
            const float wd = wobBase + wobAmp * std::sin (dsp::kTwoPi * wobPhase);
            float y[2];
            for (int c = 0; c < 2; ++c)
            {
                float x = ch[c][i];
                if (wobAmp > 0.5f) { wob[c].push (x); x = wob[c].readLinear (wd); }
                if (drive > 0) x = dsp::fastTanh (x * drive) / drive * 1.5f;
                x = f[c][0].lp (x);
                if (mode == 1) x = f[c][1].lp (x);
                if (mode == 3) x = f[c][2].hp (x);
                x = thump[c].tick (x);
                early[c].push (x);
                x += early[c].readLinear (earlyD * (c ? 1.13f : 1.0f)) * reflect;
                y[c] = x;
            }
            const float mid = (y[0] + y[1]) * 0.5f, side = (y[0] - y[1]) * 0.5f * (1.0f - narrow);
            const float g = gain.next(), m = mix.next();
            L[i] += ((mid + side) * g - L[i]) * m;
            R[i] += ((mid - side) * g - R[i]) * m;
        }
    }

private:
    double sr = 44100.0;
    dsp::Svf f[2][3];
    dsp::Biquad thump[2];
    dsp::DelayLine early[2], wob[2];
    dsp::Ramp mix, gain;
    float wobPhase = 0;
};
} // namespace ghost
