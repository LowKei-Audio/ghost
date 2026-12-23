#pragma once
// Rigor (1.3) — transient shaper: Attack punches up or softens the hits, Sustain
// lengthens or tightens the tails. No latency.
//
// Two differences of envelope followers on the linked (stereo max) level:
//   attack  = how far a fast-attack follower runs ahead of a slow-attack one
//             (large only during an onset), 0..1;
//   sustain = how far a slow-release follower hangs above a fast-release one
//             (large only in a decaying tail), 0..1.
// Gain (dB) = Attack x 15 x attack + Sustain x 15 x sustain, both controls -100..+100%.
// Speed sets the slow attack and the fast release (how long an "onset" lasts).
// Clip soft-clips the result, so punched-up peaks round off instead of overshooting.

#include "../Module.h"

namespace ghost
{
class Rigor final : public Module
{
public:
    void prepare (double sampleRate, int) override { sr = sampleRate; lastSpeed = -1.0f; reset(); }
    void reset() override
    {
        fastAtt.reset(); slowAtt.reset(); slowRel.reset(); fastRel.reset();
        gainDbSm = 0.0f;
        mix.primed = attack.primed = sustain.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        mix.setTarget (p.get (RG_MIX), n);
        attack.setTarget (p.get (RG_ATTACK), n);
        sustain.setTarget (p.get (RG_SUSTAIN), n);
        const float speed = p.get (RG_SPEED) * 0.001f;   // seconds
        if (std::abs (speed - lastSpeed) > 1.0e-7f)   // recompute only when Speed moves
        {
            fastAtt.set (0.0002f, speed * 4.0f, sr);    // follows the onset at once
            slowAtt.set (speed, speed * 4.0f, sr);       // catches up after ~Speed
            fastRel.set (0.0002f, speed * 2.0f, sr);     // lets go quickly
            slowRel.set (0.0002f, speed * 20.0f, sr);    // hangs on through the tail
            lastSpeed = speed;
        }
        const bool clip = p.getInt (RG_CLIP) != 0;
        const float smooth = dsp::timeCoef (0.0005f, sr);   // 0.5 ms: no zipper on the gain

        for (int i = 0; i < n; ++i)
        {
            const float m = mix.next(), at = attack.next(), su = sustain.next();
            const float pk = std::max (std::abs (L[i]), std::abs (R[i]));
            const float fa = fastAtt.tick (pk), sa = slowAtt.tick (pk);
            const float fr = fastRel.tick (pk), srl = slowRel.tick (pk);
            const float onset = fa > 1.0e-6f ? dsp::clamp01 ((fa - sa) / fa) : 0.0f;
            const float tail = srl > 1.0e-6f ? dsp::clamp01 ((srl - fr) / srl) : 0.0f;
            const float gDb = std::clamp (at * kRangeDb * onset + su * kRangeDb * tail, -30.0f, 18.0f);
            gainDbSm = gDb + (gainDbSm - gDb) * smooth;
            const float g = dsp::dbToGain (gainDbSm);
            float yl = L[i] * g, yr = R[i] * g;
            if (clip) { yl = softClip (yl); yr = softClip (yr); }
            L[i] += (yl - L[i]) * m;
            R[i] += (yr - R[i]) * m;
        }
    }

    /** Tests: the gain (dB) applied to the last sample. */
    float currentGainDb() const noexcept { return gainDbSm; }

private:
    static constexpr float kRangeDb = 15.0f;

    /** Transparent below 0.5, rounds smoothly into +-1. */
    static float softClip (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= 0.5f) return x;
        const float y = 0.5f + 0.5f * dsp::fastTanh ((a - 0.5f) * 2.0f);
        return x < 0 ? -y : y;
    }

    double sr = 44100.0;
    dsp::Envelope fastAtt, slowAtt, fastRel, slowRel;
    float gainDbSm = 0.0f, lastSpeed = -1.0f;
    dsp::Ramp mix, attack, sustain;
};
} // namespace ghost
