#pragma once
// Relic (1.10) — records and tapes, aged.
//
//   Medium   Vinyl (crackle and dust, a little rumble, the least hiss), Tape (hiss,
//            more wow, dropouts when worn) or Wax Cylinder (a narrow, honky band and
//            heavy crackle).
//   Age      ties the rest together: at 50% every knob means what it says; older
//            makes the crackle, hiss, wow, flutter and wear stronger and the band
//            narrower, younger the reverse.
//   Crackle  clicks (a few to about 30 a second) and a bed of fine dust.
//   Hiss     noise above about 1.5 kHz.
//   Wow, Flutter  slow (0.55 Hz plus a slow drift) and fast (9.5 Hz) pitch wobble,
//            from a delay read 3 ms back swinging up to 2.5 ms (wow) and 0.3 ms (flutter).
//   Bandwidth  how much of the spectrum survives (a low-pass and a high-pass close in).
//   Wear     saturation; on Tape, dropouts too (brief dips of the level).
//   Noise Follows  on (the default): the crackle, hiss and rumble play while you play and
//            fade out about 1.5 s after the sound stops, like a needle lifting. Off: they
//            run all the time.
// All the noise comes from the sample position and the Seed, so a render is the same
// every time, at any block size. No reported latency (the 3 ms is like a chorus's).

#include "../Module.h"

namespace ghost
{
class Relic final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& d : line) d.allocate ((int) (sr * 0.008) + 64);
        reset();
    }

    void reset() override
    {
        for (auto& d : line) d.clear();
        for (auto& f : lowPass) f.reset();
        for (auto& f : lowPass2) f.reset();
        for (auto& f : highPass) f.reset();
        for (auto& f : hissHp) f.reset();
        for (auto& f : clickBp) f.reset();
        rumbleLp.reset();
        env = 0.0f; noiseGain = -1.0f; dropGain = 1.0f; dropLeft = 0; driftK = -1;
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        if (ctx.discontinuity) reset();
        const int medium = std::clamp (p.getInt (RL_MEDIUM), 0, 2);
        // Per medium: crackle, hiss, wow amount; the band's top (wide, narrow) and bottom.
        struct Character { float crackle, hiss, wow, topWide, topNarrow, bottomWide, bottomNarrow, rumble, makeup; };
        static const Character kChar[] = {
            { 1.0f, 0.35f, 0.8f, 18000.0f, 4000.0f, 25.0f, 180.0f, 1.0f, 1.0f },   // Vinyl
            { 0.15f, 1.0f, 1.2f, 18000.0f, 3500.0f, 25.0f, 120.0f, 0.0f, 1.0f },   // Tape
            { 1.6f, 0.6f, 1.3f, 6500.0f, 2200.0f, 250.0f, 500.0f, 0.4f, 1.5f },    // Wax Cylinder (made up: its narrow band loses 4 dB)
        };
        const auto& ch = kChar[medium];
        const float age = p.get (RL_AGE);
        const float older = 0.2f + 1.6f * age;                            // 1 at 50%
        const float crackle = std::min (1.6f, p.get (RL_CRACKLE) * older * ch.crackle);
        const float hiss = std::min (1.6f, p.get (RL_HISS) * older * ch.hiss);
        const float wow = std::min (1.0f, p.get (RL_WOW) * older * ch.wow);
        const float flutter = std::min (1.0f, p.get (RL_FLUTTER) * older);
        const float wear = std::min (1.0f, p.get (RL_WEAR) * older);
        const float bw = std::clamp (p.get (RL_TONE) * (1.25f - 0.5f * age), 0.0f, 1.0f);
        const float top = ch.topNarrow * std::pow (ch.topWide / ch.topNarrow, bw);
        const float bottom = ch.bottomNarrow * std::pow (ch.bottomWide / ch.bottomNarrow, bw);
        for (auto& f : lowPass) f.set (top, sr);
        for (auto& f : lowPass2) f.set (top, sr);   // 24 dB an octave: the band really closes
        for (auto& f : highPass) f.setHz (bottom, sr);
        for (auto& f : hissHp) f.setHz (1500.0f, sr);
        for (auto& f : clickBp) f.set (medium == 2 ? 1800.0f : 3200.0f, sr);
        rumbleLp.setHz (25.0f, sr);
        const bool follow = p.getInt (RL_FOLLOW) == 1;
        const float drive = 1.0f + 3.0f * wear;
        const float relCoef = dsp::timeCoef (0.4f, sr);
        const float gainCoef = 1.0f - std::exp (-1.0f / (0.05f * (float) sr));
        mix.setTarget (p.get (RL_MIX), n);

        const float base = 0.003f * (float) sr;
        const float wowDepth = wow * 0.0025f * (float) sr, flutDepth = flutter * 0.0003f * (float) sr;
        const float clickP = crackle * 30.0f / (float) sr, dustP = crackle * 400.0f / (float) sr;
        const float dropP = medium == 1 ? wear * 0.35f / (float) sr : 0.0f;
        const uint64_t seed = ctx.seed ^ 0x52454c49u;

        for (int i = 0; i < n; ++i)
        {
            const int64_t at = ctx.samplePos + i;
            const double t = (double) at / sr;
            // Wow: a 0.55 Hz swing plus a slow drift (smoothed value noise at 0.3 Hz).
            const double u = t * 0.3;
            const int64_t k = (int64_t) std::floor (u);
            const float fr = (float) (u - (double) k), sm = fr * fr * (3.0f - 2.0f * fr);
            if (k != driftK) { driftK = k; driftA = rng::unit (rng::hash64 (seed ^ 1u, k)); driftB = rng::unit (rng::hash64 (seed ^ 1u, k + 1)); }
            const float drift = (driftA * (1.0f - sm) + driftB * sm) * 2.0f - 1.0f;
            const float w = 0.6f * (float) std::sin (6.283185307179586 * 0.55 * t) + 0.4f * drift;
            const float f = (float) std::sin (6.283185307179586 * 9.5 * t);
            const float d = base + wowDepth * w + flutDepth * f;

            const float inL = L[i], inR = R[i];
            env = std::max (std::max (std::abs (inL), std::abs (inR)), env * relCoef);
            const float noiseTarget = follow ? std::min (1.0f, env * 20.0f) : 1.0f;
            if (noiseGain < 0.0f) noiseGain = noiseTarget;
            noiseGain += (noiseTarget - noiseGain) * gainCoef;

            // Clicks (each a decaying burst through a band-pass) and dust, then hiss and rumble.
            float click = 0.0f;
            const float r1 = rng::unit (rng::hash64 (seed ^ 2u, at));
            if (r1 < clickP) click = (0.1f + 0.9f * cube (rng::unit (rng::hash64 (seed ^ 3u, at)))) * (rng::unit (rng::hash64 (seed ^ 4u, at)) < 0.5f ? -1.0f : 1.0f);
            else if (r1 < clickP + dustP) click = 0.06f * (rng::unit (rng::hash64 (seed ^ 5u, at)) * 2.0f - 1.0f);
            const float pan = click != 0.0f ? rng::unit (rng::hash64 (seed ^ 6u, at)) * 0.6f + 0.2f : 0.5f;
            float noise[2];
            for (int c = 0; c < 2; ++c)
            {
                const float white = rng::unit (rng::hash64 (seed ^ (7u + (uint64_t) c), at)) * 2.0f - 1.0f;
                const float hissS = hissHp[(size_t) c].hp (white) * hiss * 0.03f;
                const float clickS = clickBp[(size_t) c].tick (click * (c ? 1.0f - pan : pan) * 2.0f) * 0.35f;
                noise[c] = (hissS + clickS) * noiseGain;
            }
            const float rumble = ch.rumble <= 0.0f ? 0.0f : rumbleLp.lp (rng::unit (rng::hash64 (seed ^ 9u, at)) * 2.0f - 1.0f) * ch.rumble * age * 0.04f * noiseGain;

            // Tape dropouts: a dip of up to -10 dB lasting about 40 ms.
            if (dropP > 0.0f && dropLeft <= 0 && rng::unit (rng::hash64 (seed ^ 10u, at)) < dropP) dropLeft = (int) (0.04 * sr);
            const float dropTarget = dropLeft > 0 ? 1.0f - 0.68f * wear : 1.0f;
            if (dropLeft > 0) --dropLeft;
            dropGain += (dropTarget - dropGain) * 0.004f;

            float out[2];
            const float in[2] = { inL, inR };
            for (int c = 0; c < 2; ++c)
            {
                line[(size_t) c].push (in[c]);
                float y = line[(size_t) c].readLinear (d);
                y = std::tanh (y * drive) / drive;
                y = highPass[(size_t) c].hp (lowPass2[(size_t) c].tick (lowPass[(size_t) c].tick (y))) * dropGain * ch.makeup;
                out[c] = y + noise[c] + rumble;
            }
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + out[0] * wg;
            R[i] = inR * dg + out[1] * wg;
        }
        for (auto& f : lowPass) f.flush();
        for (auto& f : lowPass2) f.flush();
        for (auto& f : clickBp) f.flush();
    }

private:
    static float cube (float x) noexcept { return x * x * x; }

    struct Lp2   // a Butterworth low-pass, transposed direct form II
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float tick (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() noexcept { z1 = z2 = 0; }
        void flush() noexcept { z1 = dsp::sanitize (z1); z2 = dsp::sanitize (z2); }
        void set (double hz, double sr) noexcept
        {
            hz = std::min (hz, sr * 0.45);
            const double w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w), alpha = std::sin (w) / (2.0 * 0.70710678118654752);
            const double a0 = 1.0 + alpha, k = (1.0 - c) * 0.5;
            b0 = (float) (k / a0); b1 = (float) (2.0 * k / a0); b2 = b0;
            a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - alpha) / a0);
        }
    };
    struct Bp2   // a band-pass (constant peak), for the clicks' ring
    {
        float b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float tick (float x) noexcept { const float y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
        void reset() noexcept { x1 = x2 = y1 = y2 = 0; }
        void flush() noexcept { y1 = dsp::sanitize (y1); y2 = dsp::sanitize (y2); }
        void set (double hz, double sr) noexcept
        {
            const double w = 2.0 * 3.14159265358979323846 * hz / sr, alpha = std::sin (w) / (2.0 * 1.2);
            const double a0 = 1.0 + alpha;
            b0 = (float) (alpha / a0); a1 = (float) (-2.0 * std::cos (w) / a0); a2 = (float) ((1.0 - alpha) / a0);
        }
    };

    double sr = 44100.0;
    std::array<dsp::DelayLine, 2> line;
    std::array<Lp2, 2> lowPass, lowPass2;
    std::array<dsp::OnePole, 2> highPass, hissHp;
    std::array<Bp2, 2> clickBp;
    dsp::OnePole rumbleLp;
    dsp::Ramp mix;
    float env = 0.0f, noiseGain = -1.0f, dropGain = 1.0f;
    int dropLeft = 0;
    int64_t driftK = -1;
    float driftA = 0.5f, driftB = 0.5f;   // the wow drift's two neighbouring values
};
} // namespace ghost
